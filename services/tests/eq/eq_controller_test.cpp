// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "apollo/services/eq/eq_controller.hpp"

using namespace apollo;
using namespace apollo::services;

namespace {

EqProfile profile(const std::string& name) {
    return EqProfile{EqProfile::newId(), name, EqChannel{-2.0, {EqFilter{FilterType::Peak, 1000.0, 2.0, 1.0}}},
                     std::nullopt};
}

struct FakeSink : EqSink {
    std::vector<std::optional<std::string>> applied;
    std::vector<bool> autoPreamps;
    void setEq(const std::optional<EqProfile>& p, bool autoPreamp) override {
        applied.push_back(p ? std::optional<std::string>(p->name) : std::nullopt);
        autoPreamps.push_back(autoPreamp);
    }
};

struct Fixture {
    QTemporaryDir tmp;
    EqStore store{tmp.path().toStdString()};
    FakeSink sink;
    Config config;
    std::vector<std::string> notices;
    bool saveFails = false;
    EqProfile hd = profile("HD600");
    EqProfile iem = profile("IEM");

    Fixture() {
        store.save(hd);
        store.save(iem);
        config.eqEnabled = true;
        config.eqDefaultProfileId = hd.id;
        config.eqBindings = {{"usb-dac", iem.id}};
    }

    std::unique_ptr<EqController> make(std::optional<std::string> output) {
        auto eq = std::make_unique<EqController>(
            store, sink, std::move(output), [this] { return config; },
            [this](const Config& c) {
                if (saveFails) throw std::runtime_error("disk full");
                config = c;
            });
        QObject::connect(eq.get(), &EqController::notice,
                         [this](const QString& n) { notices.push_back(n.toStdString()); });
        return eq;
    }
};

std::optional<std::string> activeId(const EqController& eq) {
    return eq.active() ? std::optional<std::string>(eq.active()->id) : std::nullopt;
}

}  // namespace

TEST_CASE("eq controller binding switches profile", "[eq_controller]") {
    Fixture f;
    auto eq = f.make("scarlett");
    REQUIRE(activeId(*eq) == f.hd.id);
    REQUIRE(f.sink.applied.back() == "HD600");

    eq->setOutputId("usb-dac");
    REQUIRE(activeId(*eq) == f.iem.id);
    REQUIRE(f.sink.applied.back() == "IEM");
    REQUIRE(f.notices == std::vector<std::string>{"EQ: IEM"});

    eq->setEnabled(false);
    REQUIRE_FALSE(f.sink.applied.back());
    REQUIRE_FALSE(f.config.eqEnabled);

    eq->setEnabled(true);
    eq->bindToCurrentOutput(f.hd.id);
    REQUIRE(f.config.eqBindings.at("usb-dac") == f.hd.id);
    REQUIRE(eq->importText("Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 1", "New"));
    REQUIRE(eq->profiles().size() == 3);
}

TEST_CASE("eq controller resolves binding, then default, else nothing", "[eq_controller]") {
    Fixture f;
    REQUIRE(activeId(*f.make("usb-dac")) == f.iem.id);
    REQUIRE(activeId(*f.make("other")) == f.hd.id);
    REQUIRE(activeId(*f.make(std::nullopt)) == f.hd.id);

    f.config.eqDefaultProfileId.reset();
    REQUIRE_FALSE(f.make("other")->active());

    // A binding or default naming a profile that no longer exists resolves to nothing.
    f.config.eqDefaultProfileId = "gone";
    f.config.eqBindings["usb-dac"] = "gone";
    REQUIRE_FALSE(f.make("usb-dac")->active());
}

TEST_CASE("eq controller sends nothing while disabled but still tracks the active profile", "[eq_controller]") {
    Fixture f;
    f.config.eqEnabled = false;
    f.config.eqAutoPreamp = false;
    auto eq = f.make("usb-dac");
    REQUIRE(activeId(*eq) == f.iem.id);
    REQUIRE_FALSE(f.sink.applied.back());
    REQUIRE_FALSE(f.sink.autoPreamps.back());

    eq->setAutoPreamp(true);
    REQUIRE(f.config.eqAutoPreamp);
    REQUIRE(f.sink.autoPreamps.back());
}

TEST_CASE("eq controller announces only a switch between known outputs", "[eq_controller]") {
    Fixture f;
    auto eq = f.make(std::nullopt);
    eq->setOutputId("usb-dac");  // from no output: silent
    REQUIRE(f.notices.empty());
    eq->setOutputId("usb-dac");  // same output: nothing happens
    REQUIRE(f.sink.applied.size() == 2);
    eq->setOutputId("other");
    REQUIRE(f.notices == std::vector<std::string>{"EQ: HD600"});
    eq->setOutputId("speakers");  // same profile: no notice
    REQUIRE(f.notices.size() == 1);

    f.config.eqDefaultProfileId.reset();
    eq->setOutputId("headphones");
    REQUIRE(f.notices.back() == "EQ: off for this output");
}

TEST_CASE("eq controller bind without an output sets the default; nullopt unbinds", "[eq_controller]") {
    Fixture f;
    auto eq = f.make(std::nullopt);
    eq->bindToCurrentOutput(f.iem.id);
    REQUIRE(f.config.eqDefaultProfileId == f.iem.id);
    REQUIRE(activeId(*eq) == f.iem.id);

    eq->setOutputId("usb-dac");
    eq->bindToCurrentOutput(std::nullopt);
    REQUIRE_FALSE(f.config.eqBindings.contains("usb-dac"));
    eq->setDefault(std::nullopt);
    REQUIRE_FALSE(f.config.eqDefaultProfileId);
    REQUIRE_FALSE(eq->active());
    REQUIRE_FALSE(f.sink.applied.back());
}

TEST_CASE("eq controller update re-applies only the active profile", "[eq_controller]") {
    Fixture f;
    auto eq = f.make("scarlett");
    std::size_t pushes = f.sink.applied.size();

    EqProfile other = f.iem;
    other.left.preampDb = -5.0;
    eq->update(other);
    REQUIRE(f.sink.applied.size() == pushes);
    REQUIRE(f.store.get(f.iem.id)->left.preampDb == -5.0);

    EqProfile active = f.hd;
    active.left.preampDb = -6.0;
    eq->update(active);
    REQUIRE(f.sink.applied.size() == pushes + 1);
    REQUIRE(eq->active()->left.preampDb == -6.0);
}

TEST_CASE("eq controller rename duplicate delete", "[eq_controller]") {
    Fixture f;
    auto eq = f.make("usb-dac");
    eq->rename(f.iem.id, "IEM 2");
    REQUIRE(eq->active()->name == "IEM 2");
    REQUIRE(f.sink.applied.back() == "IEM 2");

    eq->duplicate(f.iem.id);
    REQUIRE(eq->profiles().size() == 3);

    f.config.eqBindings["speakers"] = f.hd.id;
    eq->remove(f.iem.id);
    REQUIRE_FALSE(f.config.eqBindings.contains("usb-dac"));
    REQUIRE(f.config.eqBindings.at("speakers") == f.hd.id);
    REQUIRE(activeId(*eq) == f.hd.id);

    eq->remove(f.hd.id);
    REQUIRE(f.config.eqBindings.empty());
    REQUIRE_FALSE(f.config.eqDefaultProfileId);
    REQUIRE_FALSE(eq->active());
    REQUIRE(eq->profiles().size() == 1);
}

TEST_CASE("eq controller ignores text that isn't AutoEq", "[eq_controller]") {
    Fixture f;
    auto eq = f.make(std::nullopt);
    REQUIRE_FALSE(eq->importText("hello", "Bad"));
    REQUIRE(eq->profiles().size() == 2);
}

TEST_CASE("eq controller turns failed writes into notices", "[eq_controller]") {
    Fixture f;
    auto eq = f.make(std::nullopt);
    f.saveFails = true;
    REQUIRE_NOTHROW(eq->setEnabled(false));
    REQUIRE_NOTHROW(eq->setDefault(f.iem.id));
    REQUIRE(f.config.eqEnabled);
    REQUIRE(f.notices == std::vector<std::string>{"Couldn't save EQ settings", "Couldn't save EQ settings"});

    f.notices.clear();
    REQUIRE_NOTHROW(eq->duplicate("missing"));
    EqProfile bad = f.hd;
    bad.id = "../bad";
    REQUIRE_NOTHROW(eq->update(bad));
    REQUIRE(f.notices == std::vector<std::string>{"Couldn't save EQ profile", "Couldn't save EQ profile"});
    REQUIRE(eq->profiles().size() == 2);
}

TEST_CASE("eq controller reads profiles and settings again after they change on disk", "[eq_controller]") {
    Fixture f;
    auto eq = f.make("scarlett");
    bool enabledChanged = false;
    QObject::connect(eq.get(), &EqController::enabledChanged, [&] { enabledChanged = true; });

    // What an import does: new files and a new config, behind the controller's back.
    EqProfile imported = profile("Imported");
    f.store.save(imported);
    f.config.eqDefaultProfileId = imported.id;
    f.config.eqAutoPreamp = !f.config.eqAutoPreamp;
    REQUIRE(eq->profiles().size() == 2);

    eq->reloadFromDisk();
    CHECK(eq->profiles().size() == 3);
    CHECK(activeId(*eq) == imported.id);
    CHECK(f.sink.applied.back() == "Imported");
    CHECK(eq->autoPreamp() == f.config.eqAutoPreamp);
    CHECK_FALSE(enabledChanged);

    f.config.eqEnabled = false;
    eq->reloadFromDisk();
    CHECK(enabledChanged);
    CHECK_FALSE(eq->enabled());
    CHECK_FALSE(f.sink.applied.back());
}
