// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFontMetricsF>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/cd/case_flight.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/album_page.hpp"
#include "apollo/ui/pages/album_parts.hpp"
#include "apollo/ui/pages/album_tracks.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;
using Catch::Approx;

namespace {

Song track(const std::string& id, int disc, int number, const std::string& artist = "Band") {
    return Song{.id = id, .title = "Song " + id, .artist = artist, .album = "Spread", .albumId = "al1",
                .durationSec = 187, .track = number, .discNumber = disc};
}

std::vector<Song> tracks() {
    return {track("a", 1, 1), track("b", 1, 2, "Guest"), track("c", 1, 3), track("d", 2, 1), track("e", 2, 2)};
}

class CaseApi : public SubsonicApi {
public:
    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string& id) override {
        return {{.id = id, .name = "Spread", .artist = "Band", .artistId = "ar1", .coverArt = "c1", .year = 2001},
                tracks()};
    }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
};

class Player : public services::PlayerActions {
public:
    services::PlayerState s;
    std::vector<int> starts;
    int mixes = 0;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>& songs, int index) override {
        starts.push_back(index);
        s.queue = songs;
        s.index = index;
        s.playing = true;
        emit stateChanged();
    }
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override { ++mixes; }
    void toggle() override {
        s.playing = !s.playing;
        emit stateChanged();
    }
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

bool waitFor(const std::function<bool()>& done, int ms = 2000) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    return done();
}

struct Rig {
    CaseApi api;
    services::Executor work{2};
    LibraryData library{api, work, std::chrono::milliseconds{0}};
    Player player;
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    Backdrop backdrop{&root, &root};
    UiContext ui{prefs, covers, backdrop, backdrop};
    PageEnv env{.ui = ui,
                .player = player,
                .api = api,
                .library = library,
                .open = [](const Dest&) {},
                .back = [] {},
                .notice = [](const QString&) {}};
};

std::unique_ptr<AlbumPage> openPage(Rig& rig, QSizeF size = QSizeF(1280, 820)) {
    auto page = std::make_unique<AlbumPage>(rig.env, QStringLiteral("al1"), &rig.root);
    page->setSize(size);
    REQUIRE(waitFor([&] { return page->state() == AlbumPage::State::Ready; }));
    page->relayout();
    return page;
}

}  // namespace

TEST_CASE("album case: wrapping to a few lines, the tile's detail line", "[album-case]") {
    const QFont font = type::body();
    const QString text = QStringLiteral("one two three four five six seven eight nine ten");
    const double word = QFontMetricsF(font).horizontalAdvance(QStringLiteral("three four "));
    const QStringList two = album_tracks::wrap(text, font, word, 2);
    REQUIRE(two.size() == 2);
    CHECK(two[1].endsWith(QChar(0x2026)));  // cut short with "…"
    CHECK(album_tracks::wrap(text, font, 10000, 3) == QStringList{text});
    CHECK(album_tracks::wrap(text, font, 0, 3) == QStringList{text});

    CHECK(album_tracks::tileDetail(track("a", 1, 1), std::string("Band")) == "3:07");
    CHECK(album_tracks::tileDetail(track("b", 1, 2, "Guest"), std::string("Band")) == "3:07 · Guest");
    CHECK(album_tracks::tileDetail(Song{.id = "x", .artist = "Solo"}, std::nullopt) == "Solo");
}

TEST_CASE("album case: the booklet spread, the open case on the left and track tiles on the right", "[album-case]") {
    Rig rig;
    auto page = openPage(rig);

    // Pages: the left 46 % less 28 + 12 px, the case 2.12 : 1 at the top, 8 px under the (here absent) chrome.
    const double split = std::round(1280 * 0.46);
    cd::JewelCase* box = page->jewelCase();
    REQUIRE(box);
    CHECK(box->position() == QPointF(28, 8));
    CHECK(box->width() == split - 40);
    CHECK(box->height() == std::round(box->width() / 2.12));
    CHECK(box->trayDisc());
    CHECK(page->title()->y() == box->y() + box->height() + 22);
    CHECK(page->title()->lines() == QStringList{"Spread"});
    CHECK(page->artistLink()->y() > page->title()->y());
    CHECK(page->playButton()->mapToItem(page.get(), QPointF()).y() > page->artistLink()->y());

    // The tracks: glass tiles 72 px tall, two columns across the right 54 %, a heading for each disc.
    ScrollView* scroller = page->scroller();
    CHECK(scroller->x() == split + 4);
    CHECK(scroller->width() == 1280 - split - 4 - 16);
    REQUIRE(page->tiles().size() == 5);
    const auto& tiles = page->tiles();
    CHECK(tiles[0]->height() == 72);
    CHECK(tiles[0]->x() == 4);
    CHECK(tiles[1]->y() == tiles[0]->y());
    CHECK(tiles[1]->x() == Approx(4 + tiles[0]->width() + 10));
    CHECK(tiles[2]->y() == tiles[0]->y() + 82);
    REQUIRE(page->discHeadings().size() == 2);
    // Disc 2 starts its own row under the heading, which sits under disc 1's last (half-full) row.
    CHECK(page->discHeadings()[1]->y() > tiles[2]->y() + 72);
    CHECK(tiles[3]->y() > page->discHeadings()[1]->y());
    CHECK(tiles[3]->x() == 4);
    CHECK(tiles[1]->detail()->text() == "3:07 · Guest");
    CHECK(tiles[0]->detail()->text() == "3:07");

    // Narrow: one column.
    page->setSize(QSizeF(760, 820));
    page->relayout();
    CHECK(page->tiles()[1]->x() == 4);
    CHECK(page->tiles()[1]->y() > page->tiles()[0]->y());
}

TEST_CASE("album case: a tile plays the album from it, the disc lifts out and turns; Mix doesn't lift", "[album-case]") {
    Rig rig;
    auto page = openPage(rig);
    CHECK_FALSE(page->discSpin()->playing());

    emit page->tiles()[3]->clicked();
    REQUIRE(rig.player.starts == std::vector<int>{3});
    CHECK(page->playingIndex() == 3);
    CHECK(page->tiles()[3]->playing());
    CHECK(page->discSpin()->playing());  // this album is playing
    // The disc rises out of the tray, which is empty meanwhile, then is back in it.
    REQUIRE(waitFor([&] { return page->liftingDisc()->isVisible(); }));
    CHECK_FALSE(page->jewelCase()->trayDisc());
    REQUIRE(waitFor([&] { return !page->liftingDisc()->isVisible(); }));
    CHECK(page->jewelCase()->trayDisc());

    rig.player.toggle();
    CHECK_FALSE(page->discSpin()->playing());

    emit page->playButton()->clicked();
    emit page->shuffleButton()->clicked();
    CHECK(rig.player.starts == std::vector<int>{3, 0, 0});
    REQUIRE(waitFor([&] { return !page->liftingDisc()->isVisible(); }));

    emit page->mixButton()->clicked();
    CHECK(rig.player.mixes == 1);
    QCoreApplication::processEvents();
    CHECK_FALSE(page->liftingDisc()->isVisible());
}

TEST_CASE("album case: the page reports its case to the flight, hides its copy until it lands, then opens", "[album-case]") {
    Rig rig;
    cd::CaseFlight flight(rig.ui, &rig.root);
    flight.setSize(QSizeF(1280, 820));
    rig.env.flight = &flight;
    const QRectF slot(600, 500, 120, 106);
    flight.launch(Album{.id = "al1", .name = "Spread", .artist = "Band"}, slot);
    REQUIRE(flight.active());

    auto page = openPage(rig);
    cd::JewelCase* box = page->jewelCase();
    // The target is the case's own box: the flight is now under way from the shelf slot towards it.
    CHECK(flight.flyingCase()->isVisible());
    const QRectF expected = cd::flight::at(slot, box->sceneBox(), flight.progress());
    CHECK(flight.flyingCase()->position().x() == Approx(expected.x()));
    CHECK(flight.flyingCase()->width() == Approx(expected.width()));
    CHECK(box->opacity() == 0);

    REQUIRE(waitFor([&] { return flight.progress() > 0.2 && flight.active(); }));
    const QRectF midway = cd::flight::at(slot, box->sceneBox(), flight.progress());
    CHECK(flight.flyingCase()->position().y() == Approx(midway.y()).margin(0.5));

    REQUIRE(waitFor([&] { return flight.landed(); }, 4000));
    CHECK(box->opacity() == 1);
    REQUIRE(waitFor([&] { return box->lidOpen() > 0.99; }));
}

TEST_CASE("album case: without a flight the lid simply opens", "[album-case]") {
    Rig rig;
    auto page = openPage(rig);
    CHECK(page->jewelCase()->opacity() == 1);
    REQUIRE(waitFor([&] { return page->jewelCase()->lidOpen() > 0.99; }));
}
