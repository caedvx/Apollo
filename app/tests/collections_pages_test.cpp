// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <algorithm>
#include <functional>
#include <memory>
#include <stdexcept>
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
#include "apollo/ui/pages/favourites_artist_card.hpp"
#include "apollo/ui/pages/favourites_page.hpp"
#include "apollo/ui/pages/playlist_page.hpp"
#include "apollo/ui/pages/playlist_parts.hpp"
#include "apollo/ui/pages/playlists_page.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/page_registry.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

Song song(const std::string& id) {
    return Song{.id = id, .title = "Song " + id, .artist = "Artist", .album = "Album", .durationSec = 100};
}

std::vector<Song> songs(int count) {
    std::vector<Song> out;
    for (int i = 0; i < count; ++i) out.push_back(song("s" + std::to_string(i)));
    return out;
}

class CollectionsApi : public SubsonicApi {
public:
    std::vector<Playlist> lists{{.id = "p1", .name = "Road trip", .songCount = 5, .durationSec = 500},
                                {.id = "p2", .name = "Auto DJ: buried", .songCount = 2, .durationSec = 200},
                                {.id = "p3", .name = "Late", .songCount = 0, .durationSec = 0}};
    std::vector<Song> tracks = songs(5);
    Starred starredItems{.artists = {Artist{.id = "ar1", .name = "Nina", .albumCount = 3}},
                         .albums = {Album{.id = "al1", .name = "Blue"}, Album{.id = "al2", .name = "Red"}},
                         .songs = songs(4)};
    bool fail = false;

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

    std::vector<Playlist> getPlaylists() override {
        if (fail) throw ApiError{"server down"};
        return lists;
    }
    PlaylistWithSongs getPlaylist(const std::string& id) override {
        if (fail) throw ApiError{"server down"};
        for (const Playlist& p : lists) {
            if (p.id == id) return {p, id == "p1" ? tracks : std::vector<Song>{}};
        }
        throw ApiError{"no such playlist"};
    }
    Starred getStarred() override {
        if (fail) throw ApiError{"server down"};
        return starredItems;
    }
};

struct PlayCall {
    std::vector<Song> songs;
    int index;
};

class RecordingPlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    std::vector<PlayCall> plays;

    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>& songs, int startIndex) override { plays.push_back({songs, startIndex}); }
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

/// Everything a page needs, without a shell: the header then sits inside the page.
struct Fixture {
    CollectionsApi api;
    RecordingPlayer player;
    services::Executor work{1};
    LibraryData library{api, work, std::chrono::milliseconds{1}};
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    QQuickItem* art = new QQuickItem(&root);
    QQuickItem* host = new QQuickItem(&root);
    Backdrop backdrop{art, host};
    UiContext ui{prefs, covers, backdrop, backdrop};
    std::vector<Dest> opened;
    PageEnv env{.ui = ui,
                .player = player,
                .api = api,
                .library = library,
                .open = [this](Dest d) { opened.push_back(d); },
                .back = [] {},
                .notice = [](QString) {}};
};

bool waitFor(const std::function<bool()>& done) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < 3000) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
}

template <class T>
T* itemAt(VirtualView* view, int index) {
    view->relayout();
    return static_cast<T*>(view->itemAt(index));
}

std::vector<std::string> ids(const std::vector<Song>& list) {
    std::vector<std::string> out;
    for (const Song& s : list) out.push_back(s.id);
    return out;
}

}  // namespace

TEST_CASE("playlists page lists every playlist, the buried one too, and a card opens its playlist", "[collections]") {
    Fixture f;
    PlaylistsPage page(f.env, &f.root);
    page.setSize(QSizeF(1000, 700));
    REQUIRE(waitFor([&] { return !page.playlists().empty(); }));

    // the old app's PlaylistsScreen shows api.getPlaylists() as it comes: "Auto DJ: buried" is meant to be seen and
    // edited by the listener (Auto DJ design), so it is not filtered out.
    CHECK(page.playlists().size() == 3);
    CHECK(page.grid()->count() == 3);
    CHECK(page.note().isEmpty());

    auto* card = itemAt<PlaylistCard>(page.grid(), 1);
    REQUIRE(card);
    CHECK(card->playlist().name == "Auto DJ: buried");
    auto* first = itemAt<PlaylistCard>(page.grid(), 0);
    emit first->clicked();
    REQUIRE(f.opened.size() == 1);
    CHECK(f.opened[0] == Dest{Dest::Kind::Playlist, QStringLiteral("p1")});
}

TEST_CASE("playlists page: error and empty notes", "[collections]") {
    Fixture f;
    f.api.fail = true;
    PlaylistsPage failing(f.env, &f.root);
    failing.setSize(QSizeF(800, 600));
    REQUIRE(waitFor([&] { return !failing.note().isEmpty(); }));
    CHECK(failing.note() == QStringLiteral("Couldn't load this: server down"));

    Fixture g;
    g.api.lists.clear();
    PlaylistsPage empty(g.env, &g.root);
    REQUIRE(waitFor([&] { return !empty.note().isEmpty(); }));
    CHECK(empty.note() == QStringLiteral("No playlists yet"));
    CHECK_FALSE(empty.grid()->isVisible());
}

TEST_CASE("playlist page: Play, Shuffle and a row play the playlist", "[collections]") {
    Fixture f;
    f.player.s.queue = {song("s2")};
    f.player.s.index = 0;
    PlaylistPage page(f.env, QStringLiteral("p1"), &f.root);
    page.setSize(QSizeF(1200, 800));
    REQUIRE(waitFor([&] { return page.playlist().has_value(); }));
    CHECK(page.list()->count() == 5);

    emit page.playButton()->clicked();
    REQUIRE(f.player.plays.size() == 1);
    CHECK(ids(f.player.plays[0].songs) == ids(f.api.tracks));
    CHECK(f.player.plays[0].index == 0);

    // Shuffle plays every song once, in some order, from the first.
    emit page.shuffleButton()->clicked();
    REQUIRE(f.player.plays.size() == 2);
    std::vector<std::string> shuffled = ids(f.player.plays[1].songs);
    std::vector<std::string> original = ids(f.api.tracks);
    std::ranges::sort(shuffled);
    std::ranges::sort(original);
    CHECK(shuffled == original);
    CHECK(f.player.plays[1].index == 0);

    auto* row = itemAt<SongRow>(page.list(), 3);
    REQUIRE(row);
    CHECK(row->song().id == "s3");
    emit row->clicked();
    REQUIRE(f.player.plays.size() == 3);
    CHECK(ids(f.player.plays[2].songs) == ids(f.api.tracks));
    CHECK(f.player.plays[2].index == 3);
}

TEST_CASE("playlist page marks the playing song and follows the player", "[collections]") {
    Fixture f;
    f.player.s.queue = {song("s2")};
    f.player.s.index = 0;
    PlaylistPage page(f.env, QStringLiteral("p1"), &f.root);
    page.setSize(QSizeF(1200, 800));
    REQUIRE(waitFor([&] { return page.playlist().has_value(); }));

    // A playing row hides its number (the playing mark stands in its place).
    auto playing = [&](int index) {
        auto* row = itemAt<SongRow>(page.list(), index);
        for (QQuickItem* child : row->childItems()) {
            if (auto* text = qobject_cast<Text*>(child); text && text->text() == QString::number(index + 1)) {
                return !text->isVisible();
            }
        }
        return false;
    };
    CHECK(playing(2));
    CHECK_FALSE(playing(1));

    f.player.s.queue = {song("s1")};
    emit f.player.stateChanged();
    CHECK(playing(1));
    CHECK_FALSE(playing(2));
}

TEST_CASE("playlist page: unknown playlist shows the error", "[collections]") {
    Fixture f;
    PlaylistPage page(f.env, QStringLiteral("nope"), &f.root);
    REQUIRE(waitFor([&] { return !page.note().isEmpty(); }));
    CHECK(page.note() == QStringLiteral("Couldn't load this: no such playlist"));
}

TEST_CASE("favourites: songs play the favourites from there; albums and artists open", "[collections]") {
    Fixture f;
    FavouritesPage page(f.env, &f.root);
    page.setSize(QSizeF(1200, 800));
    REQUIRE(waitFor([&] { return page.starred().has_value(); }));
    CHECK(page.tab() == FavouritesPage::Tab::Songs);
    CHECK(page.songs()->count() == 4);
    CHECK(page.songs()->isVisible());
    CHECK_FALSE(page.albums()->isVisible());

    auto* row = itemAt<SongRow>(page.songs(), 2);
    REQUIRE(row);
    emit row->clicked();
    REQUIRE(f.player.plays.size() == 1);
    CHECK(ids(f.player.plays[0].songs) == ids(f.api.starredItems.songs));
    CHECK(f.player.plays[0].index == 2);

    emit page.shuffleButton()->clicked();
    REQUIRE(f.player.plays.size() == 2);
    CHECK(f.player.plays[1].songs.size() == 4);

    page.setTab(FavouritesPage::Tab::Albums);
    CHECK(page.albums()->isVisible());
    CHECK_FALSE(page.songs()->isVisible());
    CHECK_FALSE(page.playAllButton()->isVisible());  // Play all and Shuffle belong to the Songs tab
    auto* tile = itemAt<AlbumTile>(page.albums(), 1);
    REQUIRE(tile);
    emit tile->clicked();
    REQUIRE(f.opened.size() == 1);
    CHECK(f.opened[0] == Dest{Dest::Kind::Album, QStringLiteral("al2")});

    page.setTab(FavouritesPage::Tab::Artists);
    auto* card = itemAt<FavouriteArtistCard>(page.artists(), 0);
    REQUIRE(card);
    emit card->clicked();
    REQUIRE(f.opened.size() == 2);
    CHECK(f.opened[1] == Dest{Dest::Kind::Artist, QStringLiteral("ar1")});
}

TEST_CASE("favourites: empty tabs say so", "[collections]") {
    Fixture f;
    f.api.starredItems.artists.clear();
    FavouritesPage page(f.env, &f.root);
    REQUIRE(waitFor([&] { return page.starred().has_value(); }));
    CHECK(page.note().isEmpty());
    page.setTab(FavouritesPage::Tab::Artists);
    CHECK(page.note() == QStringLiteral("No favourite artists yet"));
}

TEST_CASE("the registry builds the three collection pages", "[collections]") {
    Fixture f;
    PageFactory make = makePages(f.env);
    std::unique_ptr<Page> lists(make(Dest{Dest::Kind::Playlists, {}}, &f.root));
    std::unique_ptr<Page> one(make(Dest{Dest::Kind::Playlist, QStringLiteral("p1")}, &f.root));
    std::unique_ptr<Page> favourites(make(Dest{Dest::Kind::Favourites, {}}, &f.root));
    CHECK(qobject_cast<PlaylistsPage*>(lists.get()));
    CHECK(qobject_cast<PlaylistPage*>(one.get()));
    CHECK(qobject_cast<FavouritesPage*>(favourites.get()));
}
