// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/eq/biquad.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/eq/eq_controller.hpp"
#include "apollo/services/eq/eq_store.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/eq/eq_dialogs.hpp"
#include "apollo/ui/eq/eq_graph.hpp"
#include "apollo/ui/eq/eq_math.hpp"
#include "apollo/ui/eq/eq_page.hpp"
#include "apollo/ui/eq/eq_rows.hpp"
#include "apollo/ui/eq/file_portal.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/page_registry.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;
using Catch::Approx;

namespace {

const char* const HD600 =
    "Preamp: -6.2 dB\n"
    "Filter 1: ON LSC Fc 105 Hz Gain 5.5 dB Q 0.71\n"
    "Filter 2: ON PK Fc 2000 Hz Gain -3.0 dB Q 1.40\n"
    "Filter 3: ON HSC Fc 10000 Hz Gain 2.0 dB Q 0.70\n";

class NoApi : public SubsonicApi {
public:
    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string&) override { throw ApiError{"unused"}; }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
    std::vector<Playlist> getPlaylists() override { return {}; }
    PlaylistWithSongs getPlaylist(const std::string&) override { throw ApiError{"unused"}; }
    Starred getStarred() override { return {}; }
};

class IdlePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t) override {}
    void jumpTo(int) override {}
    void setVolume(int) override {}
};

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

/// Records what the controller sends to the audio.
class RecordingSink : public services::EqSink {
public:
    std::vector<std::optional<EqProfile>> sent;
    void setEq(const std::optional<EqProfile>& profile, bool) override { sent.push_back(profile); }
};

struct Fixture {
    QTemporaryDir dir;
    services::EqStore store{dir.path().toStdString()};
    RecordingSink sink;
    services::Config config{.eqEnabled = true};
    services::EqController eq{store, sink, std::string("pipewire:alsa_output.usb-FiiO_K7-00.analog-stereo"),
                              [this] { return config; }, [this](const services::Config& c) { config = c; }};
    NoApi api;
    IdlePlayer player;
    services::Executor work{1};
    LibraryData library{api, work};
    GlassPrefs prefs;
    NoCovers covers;
    QQuickWindow window;
    QQuickItem* art = new QQuickItem(window.contentItem());
    QQuickItem* host = new QQuickItem(window.contentItem());
    Backdrop backdrop{art, host};
    UiContext ui{prefs, covers, backdrop, backdrop};
    std::vector<QString> notices;
    PageEnv env{.ui = ui,
                .player = player,
                .api = api,
                .library = library,
                .open = [](Dest) {},
                .back = [] {},
                .notice = [this](QString text) { notices.push_back(text); },
                .eq = &eq};

    Fixture() { window.contentItem()->setSize(QSizeF(1200, 800)); }

    std::unique_ptr<EqPage> page() {
        auto p = std::make_unique<EqPage>(env, window.contentItem());
        p->setSize(QSizeF(1200, 800));
        p->relayout();
        return p;
    }
};

void mouse(QQuickItem* item, QEvent::Type type, QPointF scene) {
    const QPointF local = item->mapFromScene(scene);
    QMouseEvent event(type, local, scene, scene, Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(item, &event);
}

}  // namespace

TEST_CASE("eq graph maps frequency to a log axis and gain to ±15 dB", "[eq]") {
    using namespace eq_math;
    CHECK(freqToX(20, 900) == Approx(0));
    CHECK(freqToX(200, 900) == Approx(300));
    CHECK(freqToX(2000, 900) == Approx(600));
    CHECK(freqToX(20000, 900) == Approx(900));
    CHECK(xToFreq(300, 900) == Approx(200));
    CHECK(xToFreq(-50, 900) == 20);
    CHECK(xToFreq(1000, 900) == 20000);

    CHECK(gainToY(0, 280) == Approx(140));
    CHECK(gainToY(15, 280) == Approx(0));
    CHECK(gainToY(-15, 280) == Approx(280));
    CHECK(gainToY(6, 280) == Approx(84));
    CHECK(yToGain(84, 280) == Approx(6));
    CHECK(yToGain(-10, 280) == 15);
    CHECK(yToGain(400, 280) == -15);

    // The curve is held at ±30 dB, half a graph beyond the edges.
    const std::vector<double> freqs{20, 2000, 20000};
    const std::vector<double> db{0, 45, -45};
    const auto points = curvePoints(freqs, db, 900, 280);
    REQUIRE(points.size() == 3);
    CHECK(points[0] == QPointF(0, 140));
    CHECK(points[1].x() == Approx(600));
    CHECK(points[1].y() == Approx(-140));
    CHECK(points[2].y() == Approx(420));

    // A dragged handle lands on whole hertz and tenths of a dB.
    const EqFilter f = dragged(EqFilter{FilterType::Peak, 1000, 0, 1}, 300.0, 85.3, 900, 280);
    CHECK(f.fc == 200);
    CHECK(f.gainDb == Approx(5.9));
    CHECK(f.type == FilterType::Peak);
}

TEST_CASE("eq screen text helpers format labels, decimals and import names", "[eq]") {
    using namespace eq_math;
    CHECK(outputLabel(std::nullopt) == "unknown");
    CHECK(outputLabel(std::string("pipewire:alsa_output.usb-FiiO_K7-00.analog-stereo")) == "usb-FiiO_K7");
    CHECK(outputLabel(std::string("alsa:hw:2,0")) == "hw:2,0");
    CHECK(outputLabel(std::string("plain")) == "plain");

    CHECK(oneDecimal(-7.15) == "-7.1");
    CHECK(oneDecimal(3) == "3.0");
    CHECK(oneDecimal(2.25) == "2.3");
    CHECK(oneDecimal(-0.04) == "0.0");

    CHECK(importName("  HD600 ", "Preamp: 1 dB") == "HD600");
    CHECK(importName("", "Filter Settings file\nPreamp: -6 dB") == "Filter Settings file");
    CHECK(importName(" ", QString(50, u'x') + "\r\nmore") == QString(40, u'x'));

    EqFilter peak{FilterType::Peak, 1000, 2, 14};
    const EqFilter low = nextType(peak);
    CHECK(low.type == FilterType::LowShelf);
    CHECK(low.q == 10);
    CHECK(nextType(low).type == FilterType::HighShelf);
    CHECK(nextType(nextType(low)).type == FilterType::Peak);

    CHECK(withFc(peak, 50000).fc == 22000);
    CHECK(withFc(peak, 1).fc == 10);
    CHECK(withGain(peak, -99).gainDb == -30);
    CHECK(withQ(peak, 0).q == Approx(0.01));
    CHECK(withQ(peak, 40).q == 30);
}

TEST_CASE("file portal: request path, picked file and its name", "[eq]") {
    CHECK(FilePortal::requestPath(":1.42", "apollo7") == "/org/freedesktop/portal/desktop/request/1_42/apollo7");
    const QVariantMap results{{"uris", QStringList{"file:///tmp/HD600%20ParametricEQ.txt"}}};
    CHECK(FilePortal::pickedPath(0, results) == QString("/tmp/HD600 ParametricEQ.txt"));
    CHECK_FALSE(FilePortal::pickedPath(1, results));
    CHECK_FALSE(FilePortal::pickedPath(0, {}));
    CHECK_FALSE(FilePortal::pickedPath(0, {{"uris", QStringList{"https://example.com/a.txt"}}}));
    CHECK(FilePortal::nameOf("/tmp/HD600 ParametricEQ.txt") == "HD600 ParametricEQ");
    CHECK(FilePortal::nameOf("/tmp/a.b.txt") == "a.b");
}

TEST_CASE("eq page is the Equalizer destination and starts empty", "[eq]") {
    Fixture f;
    PageFactory make = makePages(f.env);
    Page* page = make(Dest{Dest::Kind::Equalizer, {}}, f.window.contentItem());
    CHECK(qobject_cast<EqPage*>(page));
    auto* eq = qobject_cast<EqPage*>(page);
    CHECK(eq->subtitle() == "Output: usb-FiiO_K7");
    CHECK_FALSE(eq->editing());
    CHECK(eq->noneRow()->selected());
    CHECK(eq->profileRows().empty());
    delete page;
}

TEST_CASE("importing makes the profile the one edited; bad text is refused", "[eq]") {
    Fixture f;
    auto page = f.page();
    CHECK_FALSE(page->importText("Broken", "nothing to see"));
    REQUIRE(page->importText(eq_math::importName("", HD600), HD600));
    REQUIRE(page->editing());
    CHECK(page->editing()->name == "Preamp: -6.2 dB");
    CHECK(f.eq.profiles().size() == 1);
    CHECK(page->profileRows().size() == 1);
    CHECK(page->profileRows()[0]->editing());
    CHECK_FALSE(page->profileRows()[0]->selected());
    CHECK(page->filterRows().size() == 3);
    CHECK(page->graph()->curve().size() == EqGraph::POINTS);
    CHECK(page->graph()->otherCurve().empty());
}

TEST_CASE("the import dialog imports pasted text, or says it couldn't", "[eq]") {
    Fixture f;
    auto page = f.page();
    page->openPasteDialog();
    auto* dialog = f.window.contentItem()->findChild<ImportDialog*>();
    REQUIRE(dialog);
    dialog->setText("not an export");
    dialog->confirm();
    CHECK(dialog->failed());
    CHECK(f.eq.profiles().empty());
    dialog->nameField()->setText("HD600");
    dialog->setText(HD600);
    CHECK_FALSE(dialog->failed());
    dialog->confirm();
    REQUIRE(f.eq.profiles().size() == 1);
    CHECK(f.eq.profiles()[0].name == "HD600");
    CHECK(page->editing()->name == "HD600");
}

TEST_CASE("picking a profile binds it to this output; None unbinds", "[eq]") {
    Fixture f;
    auto page = f.page();
    REQUIRE(page->importText("HD600", HD600));
    const std::string id = f.eq.profiles()[0].id;
    emit page->profileRows()[0]->clicked();
    CHECK(f.config.eqBindings.at("pipewire:alsa_output.usb-FiiO_K7-00.analog-stereo") == id);
    REQUIRE(f.eq.active());
    CHECK(page->profileRows()[0]->selected());
    CHECK_FALSE(page->noneRow()->selected());
    REQUIRE(f.sink.sent.back());
    CHECK(f.sink.sent.back()->id == id);

    emit page->noneRow()->clicked();
    CHECK(f.config.eqBindings.empty());
    CHECK(page->noneRow()->selected());
    CHECK_FALSE(f.sink.sent.back());
    // Still being edited after unbinding.
    REQUIRE(page->editing());
    CHECK(page->editing()->id == id);

    emit page->enableSwitch()->toggled(false);
    CHECK_FALSE(f.config.eqEnabled);
}

TEST_CASE("filter rows edit the profile through the controller", "[eq]") {
    Fixture f;
    auto page = f.page();
    REQUIRE(page->importText("HD600", HD600));
    emit page->profileRows()[0]->clicked();
    auto saved = [&] { return f.store.list().at(0).left.filters; };

    FilterRow* row = page->filterRows()[1];
    emit row->fcBox()->valueEdited(50000);
    CHECK(saved()[1].fc == 22000);
    emit row->gainBox()->valueEdited(-4.5);
    CHECK(saved()[1].gainDb == -4.5);
    CHECK(saved()[1].fc == 22000);
    emit row->qBox()->valueEdited(2);
    CHECK(saved()[1].q == 2);
    emit row->typeChip()->clicked();
    CHECK(saved()[1].type == FilterType::LowShelf);
    emit row->enabledSwitch()->toggled(false);
    CHECK_FALSE(saved()[1].enabled);
    // The audio follows the bound profile.
    REQUIRE(f.sink.sent.back());
    CHECK_FALSE(f.sink.sent.back()->left.filters[1].enabled);

    emit row->removeClicked();
    CHECK(saved().size() == 2);
    CHECK(page->filterRows().size() == 2);
    CHECK(saved()[1].fc == 10000);

    emit page->addButton()->clicked();
    REQUIRE(saved().size() == 3);
    CHECK(saved()[2].fc == 1000);
    CHECK(saved()[2].gainDb == 0);
    CHECK(saved()[2].q == 1);
    CHECK(page->filterRows().size() == 3);
}

TEST_CASE("dragging a handle moves its filter and saves it on release", "[eq]") {
    Fixture f;
    auto page = f.page();
    REQUIRE(page->importText("HD600", HD600));
    EqGraph* graph = page->graph();
    REQUIRE(graph->width() > 0);
    QQuickItem* handle = graph->handle(1);
    REQUIRE(handle);
    const QPointF start = handle->mapToScene(QPointF(8, 8));
    CHECK(graph->mapFromScene(start).x() == Approx(eq_math::freqToX(2000, graph->width())).margin(1));

    const QPointF target = graph->mapToScene(QPointF(eq_math::freqToX(500, graph->width()), eq_math::gainToY(6, graph->height())));
    mouse(handle, QEvent::MouseButtonPress, start);
    mouse(handle, QEvent::MouseMove, (start + target) / 2);
    mouse(handle, QEvent::MouseMove, target);
    // Shown at once, while the pointer moves.
    REQUIRE(page->channel());
    CHECK(page->channel()->filters[1].fc == Approx(500).margin(3));
    CHECK(page->channel()->filters[1].gainDb == Approx(6).margin(0.1));
    mouse(handle, QEvent::MouseButtonRelease, target);

    const EqFilter saved = f.store.list().at(0).left.filters[1];
    CHECK(saved.fc == Approx(500).margin(3));
    CHECK(saved.gainDb == Approx(6).margin(0.1));
    CHECK(saved.fc == std::round(saved.fc));
    CHECK(handle->mapToScene(QPointF(8, 8)).x() == Approx(target.x()).margin(1.5));
}

TEST_CASE("split ears edits one ear and draws the other; join drops the right ear", "[eq]") {
    Fixture f;
    auto page = f.page();
    REQUIRE(page->importText("HD600", HD600));
    page->splitEars();
    REQUIRE(page->editing()->right);
    CHECK(page->ear() == EqPage::Ear::Left);
    CHECK(page->graph()->otherCurve().size() == EqGraph::POINTS);

    page->setEar(EqPage::Ear::Right);
    emit page->filterRows()[0]->gainBox()->valueEdited(9);
    const EqProfile saved = f.store.list().at(0);
    CHECK(saved.right->filters[0].gainDb == 9);
    CHECK(saved.left.filters[0].gainDb == 5.5);
    CHECK(page->graph()->curve() != page->graph()->otherCurve());

    page->joinEars();
    CHECK_FALSE(f.store.list().at(0).right);
    CHECK(page->ear() == EqPage::Ear::Left);
    CHECK(page->graph()->otherCurve().empty());
}

TEST_CASE("auto preamp shows the computed preamp; manual preamp is saved", "[eq]") {
    Fixture f;
    f.config.eqAutoPreamp = false;
    services::EqController eq(f.store, f.sink, std::nullopt, [&] { return f.config; },
                              [&](const services::Config& c) { f.config = c; });
    f.env.eq = &eq;
    auto page = f.page();
    REQUIRE(page->importText("HD600", HD600));
    CHECK(page->preampText().isEmpty());
    page->setPreamp(-3.5);
    CHECK(f.store.list().at(0).left.preampDb == -3.5);

    emit page->autoSwitch()->toggled(true);
    CHECK(f.config.eqAutoPreamp);
    const EqChannel ch = f.store.list().at(0).left;
    CHECK(page->preampText() == eq_math::oneDecimal(biquad::autoPreampDb(ch, eq_math::DEFAULT_RATE)) + " dB");

    // No output known: picking sets the default profile instead.
    emit page->profileRows()[0]->clicked();
    CHECK(f.config.eqDefaultProfileId == f.store.list().at(0).id);
}

TEST_CASE("duplicate, rename and delete show in the list", "[eq]") {
    Fixture f;
    auto page = f.page();
    REQUIRE(page->importText("HD600", HD600));
    const std::string id = f.eq.profiles()[0].id;
    f.eq.duplicate(id);
    REQUIRE(page->profileRows().size() == 2);
    CHECK(page->profileRows()[1]->label() == "HD600 copy");
    f.eq.rename(id, "Sennheiser");
    CHECK(page->profileRows()[1]->label() == "Sennheiser");
    CHECK(page->editing()->name == "Sennheiser");
    f.eq.remove(id);
    CHECK(page->profileRows().size() == 1);
}
