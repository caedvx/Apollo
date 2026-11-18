// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/album_page.hpp"
#include "apollo/ui/pages/album_parts.hpp"
#include "apollo/ui/pages/album_tracks.hpp"
#include "apollo/ui/pages/home_page.hpp"
#include "apollo/ui/pages/home_sort.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

Song song(const std::string& id, int disc, int track, int seconds) {
    return Song{.id = id, .title = "Song " + id, .artist = "Band", .album = "Double", .albumId = "al1",
                .durationSec = seconds, .track = track, .discNumber = disc};
}

std::vector<Song> doubleAlbum() {
    return {song("a", 1, 1, 200), song("b", 1, 2, 100), song("c", 2, 1, 300), song("d", 2, 2, 61)};
}

/// One two-disc album, a three-album library, and an album id that always fails.
class AlbumsApi : public SubsonicApi {
public:
    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int offset) override {
        if (offset > 0) return {};
        // Server order: by name. Chronologically by artist, Zed (1970) comes before Abba (1980).
        return {{.id = "al1", .name = "Double", .artist = "Abba", .artistId = "ar1", .year = 1980},
                {.id = "al2", .name = "Early", .artist = "Zed", .artistId = "ar2", .year = 1970},
                {.id = "al3", .name = "Late", .artist = "Zed", .artistId = "ar2", .year = 1990}};
    }
    AlbumWithSongs getAlbum(const std::string& id) override {
        if (id == "bad") throw ApiError{"server down"};
        return {{.id = id, .name = "Double", .artist = "Band", .artistId = "ar9", .year = 1999, .genre = "Rock"},
                doubleAlbum()};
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

/// Records what the pages ask of the player.
class RecordingPlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    std::vector<std::vector<Song>> queues;
    std::vector<int> starts;
    struct Mix {
        std::string seed;
        SeedType type;
        std::optional<std::string> label;
    };
    std::vector<Mix> mixes;

    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>& songs, int startIndex) override {
        queues.push_back(songs);
        starts.push_back(startIndex);
    }
    void mixFromCurrent() override {}
    void mixFrom(const std::string& seed, SeedType type, const std::optional<std::string>& label) override {
        mixes.push_back({seed, type, label});
    }
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t) override {}
    void jumpTo(int) override {}
    void setVolume(int) override {}
};

class BlankCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

bool waitFor(const std::function<bool()>& done) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
}

/// Everything a page needs, with the opened destinations recorded.
struct Rig {
    AlbumsApi api;
    services::Executor work{2};
    LibraryData library{api, work, std::chrono::milliseconds{0}};
    RecordingPlayer player;
    GlassPrefs prefs;
    BlankCovers covers;
    QQuickItem root;
    Backdrop backdrop{&root, &root};
    UiContext ui{prefs, covers, backdrop, backdrop};
    std::vector<Dest> opened;
    PageEnv env{.ui = ui,
                .player = player,
                .api = api,
                .library = library,
                .open = [this](const Dest& dest) { opened.push_back(dest); },
                .back = [] {},
                .notice = [](const QString&) {}};
};

using Lines = std::vector<album_tracks::Line>;
using album_tracks::Line;

}  // namespace

TEST_CASE("album tracks: disc headings only on multi-disc albums, totals and facts", "[albums]") {
    const std::vector<Song> songs = doubleAlbum();
    CHECK(album_tracks::lines(songs) == Lines{{Line::Kind::Disc, 1}, {Line::Kind::Song, 0}, {Line::Kind::Song, 1},
                                              {Line::Kind::Disc, 2}, {Line::Kind::Song, 2}, {Line::Kind::Song, 3}});
    const std::vector<Song> single{song("a", 1, 1, 10), song("b", 1, 2, 10)};
    CHECK(album_tracks::lines(single) == Lines{{Line::Kind::Song, 0}, {Line::Kind::Song, 1}});
    const std::vector<Song> untagged{Song{.id = "x"}, Song{.id = "y"}};
    CHECK(album_tracks::lines(untagged) == Lines{{Line::Kind::Song, 0}, {Line::Kind::Song, 1}});

    CHECK(album_tracks::totalSeconds(songs) == 661);
    const AlbumWithSongs album{{.id = "al1", .name = "Double", .year = 1999, .genre = "Rock"}, songs};
    CHECK(album_tracks::facts(album) == "1999 · 4 songs · 11:01");
    CHECK(album_tracks::songCount(1) == "1 song");

    std::vector<Song> flac = songs;
    flac[0].suffix = "flac";
    flac[0].samplingRate = 44100;
    flac[0].bitDepth = 24;
    CHECK(album_tracks::format(flac) == "FLAC · 44.1 kHz · 24-bit");
    flac[0].samplingRate = 48000;
    flac[0].bitDepth.reset();
    CHECK(album_tracks::format(flac) == "FLAC · 48 kHz");
    CHECK(album_tracks::format({}).isEmpty());
}

TEST_CASE("album page: tiles play the album from that song; Play, Shuffle and Mix", "[albums]") {
    Rig rig;
    AlbumPage page(rig.env, QStringLiteral("al1"), &rig.root);
    page.setSize(QSizeF(1000, 800));
    REQUIRE(waitFor([&] { return page.state() == AlbumPage::State::Ready; }));
    page.relayout();

    REQUIRE(page.tiles().size() == 4);
    REQUIRE(page.discHeadings().size() == 2);
    CHECK(page.discHeadings()[0]->text() == "Disc 1");
    CHECK(page.discHeadings()[1]->text() == "Disc 2");
    // Disc 2's heading sits between the second and third rows.
    CHECK(page.discHeadings()[1]->y() > page.tiles()[1]->y());
    CHECK(page.discHeadings()[1]->y() < page.tiles()[2]->y());

    emit page.tiles()[2]->clicked();
    REQUIRE(rig.player.queues.size() == 1);
    CHECK(rig.player.queues[0] == doubleAlbum());
    CHECK(rig.player.starts[0] == 2);

    emit page.playButton()->clicked();
    CHECK(rig.player.starts.back() == 0);
    CHECK(rig.player.queues.back() == doubleAlbum());

    emit page.shuffleButton()->clicked();
    REQUIRE(rig.player.queues.size() == 3);
    CHECK(rig.player.starts.back() == 0);
    std::vector<Song> shuffled = rig.player.queues.back();
    auto byId = [](const Song& a, const Song& b) { return a.id < b.id; };
    std::ranges::sort(shuffled, byId);
    CHECK(shuffled == doubleAlbum());  // the same songs, in some order

    emit page.mixButton()->clicked();
    REQUIRE(rig.player.mixes.size() == 1);
    CHECK(rig.player.mixes[0].seed == "al1");
    CHECK(rig.player.mixes[0].type == SeedType::Album);
    CHECK(rig.player.mixes[0].label == "Double");

    emit page.artistLink()->clicked();
    REQUIRE(rig.opened.size() == 1);
    CHECK(rig.opened[0] == Dest{Dest::Kind::Artist, QStringLiteral("ar9")});
}

TEST_CASE("album page: the playing song's tile is lit and follows the player", "[albums]") {
    Rig rig;
    rig.player.s.queue = doubleAlbum();
    rig.player.s.index = 1;
    AlbumPage page(rig.env, QStringLiteral("al1"), &rig.root);
    REQUIRE(waitFor([&] { return page.state() == AlbumPage::State::Ready; }));
    CHECK(page.playingIndex() == 1);
    rig.player.s.index = 3;
    emit rig.player.stateChanged();
    CHECK(page.playingIndex() == 3);
    rig.player.s.queue.clear();
    rig.player.s.index = -1;
    emit rig.player.stateChanged();
    CHECK(page.playingIndex() == -1);
}

TEST_CASE("album page: a failed load says so, in the old app's words", "[albums]") {
    Rig rig;
    AlbumPage page(rig.env, QStringLiteral("bad"), &rig.root);
    REQUIRE(waitFor([&] { return page.state() == AlbumPage::State::Failed; }));
    CHECK(page.errorText()->isVisible());
    CHECK(page.errorText()->text() == "Couldn't load this: server down");
    CHECK(page.tiles().empty());
}

TEST_CASE("home sorts: labels, server types and orders", "[albums]") {
    CHECK(home_sort::label(HomeSort::ArtistChrono) == "Artist (chronological)");
    CHECK(home_sort::apiType(HomeSort::Newest) == "newest");
    CHECK(home_sort::apiType(HomeSort::TopRated) == "highest");

    std::vector<Album> albums{{.id = "1", .artist = "The Zombies", .year = 1968},
                              {.id = "2", .artist = "Abba", .year = 1976},
                              {.id = "3", .artist = "Abba", .year = 1974},
                              {.id = "4", .artist = "Yes", .artistId = "y", .year = 1971}};
    auto ids = [](const std::vector<Album>& list) {
        std::string out;
        for (const Album& a : list) out += a.id;
        return out;
    };
    // Artist A–Z ignores "the ", then oldest first; an alias name counts as the artist's.
    CHECK(ids(home_sort::arrange(HomeSort::ArtistAZ, albums, {})) == "3241");
    CHECK(ids(home_sort::arrange(HomeSort::ArtistAZ, albums, {{"y", "Aardvark"}})) == "4321");
    CHECK(ids(home_sort::arrange(HomeSort::ArtistChrono, albums, {})) == "1432");
    CHECK(ids(home_sort::arrange(HomeSort::Newest, albums, {})) == "1234");

    CHECK(home_sort::resumeIndex(albums, "3", 0) == 2);
    CHECK(home_sort::resumeIndex(albums, "gone", 9) == 3);
    CHECK(home_sort::resumeIndex({}, "3", 2) == 0);
}

TEST_CASE("home page: albums in the default order; tiles open and play their album", "[albums]") {
    Rig rig;
    HomePage page(rig.env, &rig.root);
    page.setSize(QSizeF(1000, 800));
    REQUIRE(waitFor([&] { return page.state() == HomePage::State::Ready; }));
    page.relayout();
    page.grid()->relayout();

    REQUIRE(page.albums().size() == 3);
    CHECK(page.albums()[0].id == "al2");  // Zed's first year (1970) comes before Abba's
    CHECK(page.albums()[1].id == "al3");
    CHECK(page.albums()[2].id == "al1");

    auto* tile = dynamic_cast<AlbumTile*>(page.grid()->itemAt(2));
    REQUIRE(tile);
    CHECK(tile->album().id == "al1");
    emit tile->clicked();
    REQUIRE(rig.opened.size() == 1);
    CHECK(rig.opened[0] == Dest{Dest::Kind::Album, QStringLiteral("al1")});

    emit tile->playClicked();
    REQUIRE(waitFor([&] { return !rig.player.queues.empty(); }));
    CHECK(rig.player.queues[0] == doubleAlbum());
    CHECK(rig.player.starts[0] == 0);
}

TEST_CASE("home page: a sort is kept, and so is the scroll position, when you come back", "[albums]") {
    Rig rig;
    {
        HomePage page(rig.env, &rig.root);
        REQUIRE(waitFor([&] { return page.state() == HomePage::State::Ready; }));
        page.setSort(HomeSort::Newest);
        REQUIRE(waitFor([&] { return page.state() == HomePage::State::Ready && page.albums()[0].id == "al1"; }));
    }
    HomePage again(rig.env, &rig.root);
    CHECK(again.sort() == HomeSort::Newest);
}

TEST_CASE("home page: comes back scrolled to the same album", "[albums]") {
    Rig rig;
    // Enough albums to scroll: the fake library's three, many times over under distinct ids.
    struct ManyApi : AlbumsApi {
        std::vector<Album> getAlbumList2(const std::string&, int size, int offset) override {
            std::vector<Album> page;
            for (int i = offset; i < std::min(300, offset + size); ++i) {
                page.push_back({.id = "m" + std::to_string(i), .name = "Album", .artist = "A", .year = 1900 + i});
            }
            return page;
        }
    };
    ManyApi many;
    LibraryData library(many, rig.work, std::chrono::milliseconds{0});
    PageEnv env{.ui = rig.ui, .player = rig.player, .api = many, .library = library, .open = {}, .back = {},
                .notice = {}};
    double offset = 0;
    {
        HomePage page(env, &rig.root);
        page.setSize(QSizeF(1000, 700));
        REQUIRE(waitFor([&] { return page.state() == HomePage::State::Ready; }));
        page.relayout();
        page.grid()->relayout();
        page.grid()->scrollTo(page.grid()->headerHeight() + 10 * page.grid()->metrics().stride + 30);
        offset = page.grid()->offset();
        // As when the shell tears a page down: it is out of the scene before it is destroyed.
        page.setVisible(false);
    }
    HomePage again(env, &rig.root);
    again.setSize(QSizeF(1000, 700));
    REQUIRE(waitFor([&] { return again.state() == HomePage::State::Ready; }));
    again.relayout();
    CHECK(again.grid()->offset() == offset);
}

TEST_CASE("home page: a failed load says so", "[albums]") {
    struct DownApi : AlbumsApi {
        std::vector<Album> getAlbumList2(const std::string&, int, int) override { throw ApiError{"no route"}; }
    };
    Rig rig;
    DownApi down;
    LibraryData library(down, rig.work, std::chrono::milliseconds{0});
    PageEnv env{.ui = rig.ui, .player = rig.player, .api = down, .library = library, .open = {}, .back = {},
                .notice = {}};
    HomePage page(env, &rig.root);
    REQUIRE(waitFor([&] { return page.state() == HomePage::State::Failed; }));
    CHECK(page.errorText()->text() == "Couldn't load this: no route");
    CHECK(page.grid()->count() == 0);
}
