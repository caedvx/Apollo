// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "apollo/eq/eq_json.hpp"
#include "apollo/services/eq/eq_store.hpp"

using namespace apollo;
using namespace apollo::services;

namespace {

EqProfile profile(const std::string& name) {
    return EqProfile{EqProfile::newId(), name, EqChannel{-2.0, {EqFilter{FilterType::Peak, 1000.0, 2.0, 1.0}}},
                     std::nullopt};
}

std::filesystem::path pathOf(const QTemporaryDir& dir) { return dir.path().toStdString(); }

std::vector<std::string> names(const std::vector<EqProfile>& profiles) {
    std::vector<std::string> out;
    for (const EqProfile& p : profiles) out.push_back(p.name);
    return out;
}

}  // namespace

TEST_CASE("eq store save list rename duplicate delete", "[eq_store]") {
    QTemporaryDir tmp;
    EqStore store(pathOf(tmp));
    EqProfile a = profile("HD600");
    store.save(a);
    auto listed = store.list();
    REQUIRE(listed.size() == 1);
    REQUIRE(profileToJson(listed[0]) == profileToJson(a));

    store.rename(a.id, "HD 600");
    REQUIRE(store.list().at(0).name == "HD 600");

    EqProfile copy = store.duplicate(a.id);
    REQUIRE(copy.id != a.id);
    REQUIRE(copy.name == "HD 600 copy");

    store.remove(a.id);
    listed = store.list();
    REQUIRE(listed.size() == 1);
    REQUIRE(listed[0].id == copy.id);
}

TEST_CASE("eq store writes <id>.json in the the old app format and leaves no tmp file", "[eq_store]") {
    QTemporaryDir tmp;
    EqStore store(pathOf(tmp) / "eq");
    EqProfile a = profile("A");
    store.save(a);
    auto file = pathOf(tmp) / "eq" / (a.id + ".json");
    std::ifstream in(file);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(text == profileToJson(a));
    REQUIRE_FALSE(std::filesystem::exists(pathOf(tmp) / "eq" / (a.id + ".json.tmp")));
}

TEST_CASE("eq store sorts by lowercased name and skips bad files", "[eq_store]") {
    QTemporaryDir tmp;
    EqStore store(pathOf(tmp));
    store.save(profile("beta"));
    store.save(profile("Alpha"));
    store.save(profile("Ärger"));
    std::ofstream(pathOf(tmp) / "broken.json") << "{ not json";
    std::ofstream(pathOf(tmp) / "other.txt") << profileToJson(profile("Txt"));
    std::ofstream(pathOf(tmp) / "x.json.tmp") << profileToJson(profile("Tmp"));
    std::filesystem::create_directory(pathOf(tmp) / "dir.json");
    REQUIRE(names(store.list()) == std::vector<std::string>{"Alpha", "beta", "Ärger"});
}

TEST_CASE("eq store missing dir and missing ids", "[eq_store]") {
    QTemporaryDir tmp;
    EqStore store(pathOf(tmp) / "absent");
    REQUIRE(store.list().empty());
    REQUIRE_FALSE(store.get("nope"));
    store.remove("nope");
    store.rename("nope", "x");
    REQUIRE(store.list().empty());
    REQUIRE_THROWS_AS(store.duplicate("nope"), std::runtime_error);
}

TEST_CASE("eq store skips and refuses ids that aren't safe file names", "[eq_store]") {
    QTemporaryDir tmp;
    EqStore store(pathOf(tmp) / "eq");
    store.save(profile("Good"));
    EqProfile evil = profile("Evil");
    evil.id = "../escape";
    std::ofstream(pathOf(tmp) / "eq" / "evil.json") << profileToJson(evil);
    REQUIRE(names(store.list()) == std::vector<std::string>{"Good"});
    REQUIRE_FALSE(store.get("../escape"));
    REQUIRE_THROWS_AS(store.save(evil), std::invalid_argument);
    REQUIRE_FALSE(std::filesystem::exists(pathOf(tmp) / "escape.json"));
}
