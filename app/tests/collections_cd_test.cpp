// SPDX-License-Identifier: AGPL-3.0-or-later
// The collection pages in the CD world: playlists as jewel cases, songs as glass tiles, the Songs page as album runs.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFontMetricsF>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/cd/case_geometry.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/collection_song_tile.hpp"
#include "apollo/ui/pages/playlist_page.hpp"
#include "apollo/ui/pages/playlist_parts.hpp"
#include "apollo/ui/pages/songs_page.hpp"
#include "apollo/ui/pages/songs_runs.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;
using Catch::Approx;

namespace {

Song track(const std::string& id, const std::string& album, int number) {
    return Song{.id = id, .title = "Title " + id, .artist = "Nina", .album = album, .albumId = "al-" + album,
                .coverArt = "c-" + album, .durationSec = 100, .track = number, .year = 1999};
}

class Api : public SubsonicApi {
public:
    std::vector<Song> library;
    PlaylistWithSongs list{.playlist = {.id = "p1", .name = "Road trip", .songCount = 3, .durationSec = 300,
                                        .coverArt = "pl-1", .owner = "ann"},
                           .songs = {track("a", "One", 1), track("b", "One", 2), track("c", "Two", 1)}};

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
    std::vector<Playlist> getPlaylists() override { return {list.playlist}; }
    PlaylistWithSongs getPlaylist(const std::string&) override { return list; }
    std::vector<Song> searchSongs(const std::string&, int size, int offset) override {
        std::vector<Song> page;
        for (int i = offset; i < std::min(static_cast<int>(library.size()), offset + size); ++i) {
            page.push_back(library[static_cast<size_t>(i)]);
        }
        return page;
    }
    void star(const StarTargets&) override {}
    void unstar(const StarTargets&) override {}
};

class Player : public services::PlayerActions {
public:
    services::PlayerState s;
    std::vector<std::vector<Song>> queues;
    std::vector<int> starts;

    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>& songs, int start) override {
        queues.push_back(songs);
        starts.push_back(start);
    }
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

struct Fixture {
    Api api;
    Player player;
    services::Executor work{1};
    LibraryData library{api, work, std::chrono::milliseconds{0}};
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    QQuickItem* art = new QQuickItem(&root);
    QQuickItem* host = new QQuickItem(&root);
    Backdrop backdrop{art, host};
    UiContext ui{prefs, covers, backdrop, backdrop};
    PageEnv env{.ui = ui, .player = player, .api = api, .library = library, .open = [](Dest) {}, .back = [] {},
                .notice = [](QString) {}};
};

bool waitFor(const std::function<bool()>& done) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < 3000) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    return done();
}

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

}  // namespace

TEST_CASE("a playlist is dressed as a case: its cover, its name, its owner as the artist", "[collections-cd]") {
    const Playlist p{.id = "p9", .name = "Night drive", .songCount = 12, .coverArt = "pl-9", .owner = "ann"};
    const Album album = playlistCase(p);
    CHECK(album.id == "p9");
    CHECK(album.name == "Night drive");
    CHECK(album.artist == std::optional<std::string>("ann"));
    CHECK(album.coverArt == std::optional<std::string>("pl-9"));
    CHECK(album.songCount == std::optional<int>(12));
}

TEST_CASE("a playlist card holds its case at 142 : 125 with the name 12 under it", "[collections-cd]") {
    Fixture f;
    PlaylistCard card(f.ui, &f.root);
    card.setPlaylist(f.api.list.playlist);
    card.setSize(QSizeF(228, PlaylistCard::heightFor(228)));

    // CollectionPages: padding 16, the case as wide as the inside, Spacer 12, name, detail.
    cd::JewelCase* box = card.jewelCase();
    CHECK(box->position() == QPointF(16, 16));
    CHECK(box->width() == 196);
    CHECK(box->height() == Approx(196.0 * 125 / 142));
    CHECK(box->cover() == QStringLiteral("pl-1"));
    CHECK(PlaylistCard::heightFor(228) ==
          Approx(16 + 196.0 * 125 / 142 + 12 + lineHeight(type::body()) + lineHeight(type::detail()) + 16));
}

TEST_CASE("a song tile: 76 tall, cover, title, artist · album, place · time, heart on hover", "[collections-cd]") {
    Fixture f;
    SongTile tile(f.ui, &f.root);
    tile.setSize(QSizeF(320, SongTile::HEIGHT));
    tile.setSong(track("a", "One", 1), 3);
    CHECK(SongTile::heightFor(500) == 76);
    CHECK(tile.title()->text() == QStringLiteral("Title a"));
    CHECK(tile.detail()->text() == QStringLiteral("Nina · One"));
    CHECK(tile.facts()->text() == QStringLiteral("3 · 1:40"));
    // 12 in, the 52 px cover, 12 more: the text starts at 76.
    CHECK(tile.title()->x() == 76);
    CHECK_FALSE(tile.heart()->isVisible());

    // The heart shows for a favourite and writes through the library.
    followMarks(f.env, &tile);
    f.library.setStarred(StarTargets{.songIds = {"a"}}, true);
    CHECK(tile.starred());
    CHECK(tile.heart()->isVisible());
    CHECK(tile.heart()->x() == 320 - 12 - 30);

    tile.setPlaying(true);
    CHECK(tile.playing());
}

TEST_CASE("the playlist page: a case on the left, song tiles at least 300 wide on the right", "[collections-cd]") {
    Fixture f;
    PlaylistPage page(f.env, QStringLiteral("p1"), &f.root);
    page.setSize(QSizeF(1400, 900));
    REQUIRE(waitFor([&] { return page.playlist().has_value(); }));

    // The column is 0.36 of the width less 28 + 12; the case fills it at 142 : 125.
    const double inner = std::floor(1400 * 0.36) - 28 - 12;
    CHECK(page.jewelCase()->width() == Approx(inner));
    CHECK(page.jewelCase()->height() == Approx(inner * 125 / 142));
    CHECK(page.jewelCase()->cover() == QStringLiteral("pl-1"));

    const virtual_layout::Grid grid = page.list()->metrics();
    CHECK(grid.tileHeight == 76);
    CHECK(grid.tileWidth >= 300);
    CHECK(grid.stride == 86);
    page.list()->relayout();
    CHECK(qobject_cast<SongTile*>(page.list()->itemAt(0)));
}

TEST_CASE("run list: items of their own heights, a gap apart, only the visible ones", "[collections-cd]") {
    QQuickItem root;
    RunList list(&root);
    list.setSize(QSizeF(800, 400));
    list.setGap(16);
    list.setHeights({200, 100, 400, 50});
    CHECK(list.count() == 4);
    CHECK(list.top(1) == 216);
    CHECK(list.top(3) == 216 + 116 + 416);

    list.setOverscan(0);
    int made = 0;
    list.setDelegate(
        [&](QQuickItem* parent) {
            ++made;
            return new QQuickItem(parent);
        },
        [](QQuickItem*, int) {});
    list.relayout();
    CHECK(list.contentHeight() == 200 + 100 + 400 + 50 + 3 * 16);
    // 400 tall from the top: the first two and the start of the third.
    CHECK(list.shown() == virtual_layout::Range{0, 3});
    CHECK(list.itemAt(2)->y() == 332);
    CHECK(list.itemAt(2)->height() == 400);
    list.scrollTo(340);
    list.relayout();
    CHECK(list.shown() == virtual_layout::Range{2, 3});
}

TEST_CASE("an album run: the taller of its case column and its tracks, 20 in all round", "[collections-cd]") {
    const Song first = track("a", "One", 1);
    const double column = 164 + 12 + lineHeight(type::section()) + lineHeight(type::detail());
    CHECK(AlbumRunCard::heightFor(first, 2) == Approx(20 + column + 20));
    CHECK(AlbumRunCard::heightFor(first, 12) == Approx(20 + 12 * 38 + 11 * 2 + 20));
}

TEST_CASE("an album run card: the case plays the album, a track plays the list from itself", "[collections-cd]") {
    Fixture f;
    const std::vector<Song> ordered{track("x", "Zero", 1), track("a", "One", 1), track("b", "One", 2)};
    AlbumRunCard card(f.env, &f.root);
    card.setSize(QSizeF(900, AlbumRunCard::heightFor(ordered[1], 2)));
    card.setRun(ordered, SongsRun{.start = 1, .size = 2}, "b");

    CHECK(card.caseButton()->objectName() == QStringLiteral("run:al-One"));
    CHECK(card.caseButton()->position() == QPointF(20, 20));
    CHECK(card.jewelCase()->size() == QSizeF(184, 164));
    CHECK(card.jewelCase()->cover() == QStringLiteral("c-One"));
    const std::vector<RunTrack*> rows = card.tracks();
    REQUIRE(rows.size() == 2);
    // 20 in, the 184 px column, 24 more; each row 38 tall, 2 apart.
    CHECK(rows[0]->position() == QPointF(228, 20));
    CHECK(rows[1]->y() == 60);
    CHECK(rows[0]->width() == 900 - 228 - 20);
    CHECK_FALSE(rows[0]->playing());
    CHECK(rows[1]->playing());

    int whole = 0;
    int from = -1;
    QObject::connect(&card, &AlbumRunCard::playRun, [&] { ++whole; });
    QObject::connect(&card, &AlbumRunCard::playFrom, [&](int index) { from = index; });
    emit card.caseButton()->clicked();
    emit rows[1]->clicked();
    CHECK(whole == 1);
    CHECK(from == 2);

    // Reused for a shorter run, the spare row hides.
    card.setRun(ordered, SongsRun{.start = 0, .size = 1}, "");
    CHECK(card.tracks().size() == 1);
    CHECK_FALSE(rows[1]->isVisible());
}

TEST_CASE("a run track: stars and heart on hover or when set, the time flush right", "[collections-cd]") {
    Fixture f;
    RunTrack row(f.ui, &f.root);
    row.setSize(QSizeF(600, RunTrack::HEIGHT));
    row.setSong(track("a", "One", 4));
    CHECK_FALSE(row.stars()->isVisible());
    CHECK_FALSE(row.heart()->isVisible());
    row.setRating(3);
    CHECK(row.stars()->isVisible());
    // From the right: 10 padding, 48 for the time, 34 for the heart, 88 for the stars.
    CHECK(row.stars()->x() == 600 - 10 - 48 - 34 - 88);
    CHECK(row.heart()->x() == 600 - 10 - 48 - 34);
}

TEST_CASE("the songs page shows one card per album, never wider than 1100 and centred", "[collections-cd]") {
    Fixture f;
    for (int i = 0; i < 40; ++i) {
        f.api.library.push_back(track("s" + std::to_string(i), "Album " + std::to_string(i / 4), i % 4 + 1));
    }
    SongsPage page(f.env, &f.root);
    page.setSize(QSizeF(1600, 900));
    REQUIRE(waitFor([&] { return page.arrangement().ordered.size() == 40; }));
    CHECK(page.list()->count() == 10);
    page.list()->relayout();
    auto* card = qobject_cast<AlbumRunCard*>(page.list()->itemAt(0));
    REQUIRE(card);
    CHECK(card->width() == 1100);
    CHECK(card->mapToItem(&page, QPointF(0, 0)).x() == 250);
    CHECK(card->tracks().size() == 4);
}
