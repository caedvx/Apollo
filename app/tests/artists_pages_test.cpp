// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QQuickItem>
#include <QThread>
#include <chrono>
#include <optional>
#include <string>
#include <thread>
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
#include "apollo/ui/pages/artist_case_tile.hpp"
#include "apollo/ui/pages/artist_page.hpp"
#include "apollo/ui/pages/artists_page.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/page_registry.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

/// Six library artists; "Ye" is an alias of Kanye West. Each album has two songs; one album answers slowly so
/// "Play all" has to put albums arriving out of order back in place.
class ArtistsApi : public SubsonicApi {
public:
    void ping() override {}
    std::vector<Artist> getArtists() override {
        return {{.id = "b1", .name = "The Beatles", .albumCount = 3},
                {.id = "k2", .name = "Ye", .albumCount = 1, .starred = true},
                {.id = "e1", .name = "Ólafur Arnalds", .albumCount = 1},
                {.id = "a1", .name = "ABBA", .albumCount = 1},
                {.id = "k1", .name = "Kanye West", .albumCount = 2},
                {.id = "d1", .name = "2Pac", .albumCount = 1}};
    }
    ArtistWithAlbums getArtist(const std::string& id) override {
        if (id == "k1") {
            return {{.id = "k1", .name = "Kanye West", .coverArt = "ar-k1"},
                    {{.id = "kal2", .name = "The College Dropout", .artist = "Kanye West", .year = 2004},
                     {.id = "kal1", .name = "My Beautiful Dark Twisted Fantasy", .artist = "Kanye West", .year = 2010}}};
        }
        if (id == "k2") return {{.id = "k2", .name = "Ye"}, {{.id = "kal3", .name = "ye", .artist = "Ye", .year = 2018}}};
        throw ApiError{"no such artist"};
    }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string& id) override {
        if (id == "kal3") std::this_thread::sleep_for(std::chrono::milliseconds{60});
        return {{.id = id, .name = id}, {{.id = id + "-1", .title = "One"}, {.id = id + "-2", .title = "Two"}}};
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

struct Mix {
    std::string seed;
    SeedType type;
    std::optional<std::string> label;
};

class RecordingPlayer : public services::PlayerActions {
public:
    std::vector<std::vector<Song>> queues;
    std::vector<Mix> mixes;

    services::PlayerState state() const override { return {}; }
    void playQueue(const std::vector<Song>& songs, int) override { queues.push_back(songs); }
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

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

/// Everything a page needs, with Kanye West and Ye merged; records where the page asked to go.
struct World {
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    QQuickItem* pages = new QQuickItem(&root);
    QQuickItem* chrome = new QQuickItem(&root);
    Backdrop backdrop{pages, chrome};
    UiContext ui{prefs, covers, backdrop, backdrop};
    ArtistsApi api;
    RecordingPlayer player;
    services::Executor work{2};
    LibraryData library{api, work, std::chrono::milliseconds{0}};
    std::vector<Dest> opened;
    std::vector<QString> notices;
    PageEnv env{.ui = ui,
                .player = player,
                .api = api,
                .library = library,
                .open = [this](Dest dest) { opened.push_back(dest); },
                .back = [] {},
                .notice = [this](QString text) { notices.push_back(text); }};

    World() { library.setAliases(ArtistAliases({{"k2", "k1"}}, {{"k1", {"k1", "k2"}}}, {{"k1", "Kanye West"}})); }
};

bool waitFor(const std::function<bool()>& done) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
}

std::vector<std::string> ids(const std::vector<Song>& songs) {
    std::vector<std::string> out;
    for (const Song& s : songs) out.push_back(s.id);
    return out;
}

}  // namespace

TEST_CASE("artists file under their letter, ignoring a leading The", "[artists]") {
    CHECK(artistLetter("The Beatles") == u'B');
    CHECK(artistLetter("the xx") == u'X');
    CHECK(artistLetter("abba") == u'A');
    CHECK(artistLetter("2Pac") == u'#');
    CHECK(artistLetter("Ólafur Arnalds") == u'#');
    CHECK(artistLetter("") == u'#');
    CHECK(artistLetter("Theo Parrish") == u'T');
    CHECK(artistAlbumCount(1) == "1 album");
    CHECK(artistAlbumCount(4) == "4 albums");
}

TEST_CASE("the artist summary gives the count and the span of years", "[artists]") {
    CHECK(artistSummary({}) == "0 albums");
    CHECK(artistSummary({{.id = "x", .year = 1999}}) == "1 album · 1999");
    CHECK(artistSummary({{.id = "x", .year = 2018}, {.id = "y"}, {.id = "z", .year = 2004}}) == "3 albums · 2004–2018");
    CHECK(artistSummary({{.id = "x", .year = 2001}, {.id = "y", .year = 2001}}) == "2 albums · 2001");
}

TEST_CASE("the artists page shows every identity once, A to Z, and jumps by letter", "[artists]") {
    World w;
    ArtistsPage page(w.env, &w.root);
    page.setSize(QSizeF(1200, 800));
    page.setChrome(60, 80);
    CHECK(page.loading());
    REQUIRE(waitFor([&] { return !page.loading(); }));

    std::vector<std::string> names;
    for (const Artist& a : page.artists()) names.push_back(a.name);
    // Ye folds into Kanye West; sorted ignoring "The"; bytes past ASCII sort last.
    CHECK(names == std::vector<std::string>{"2Pac", "ABBA", "The Beatles", "Kanye West", "Ólafur Arnalds"});
    CHECK(page.artists()[3].id == "k1");
    CHECK(page.artists()[3].albumCount == 3);
    CHECK(page.artists()[3].starred);

    // The first index filed under each letter, so the second "#" doesn't move it.
    const std::map<QChar, int> starts = artistLetterStarts(page.artists());
    CHECK(starts.at(u'#') == 0);
    CHECK(starts.at(u'B') == 2);
    CHECK(starts.at(u'K') == 3);
    CHECK(page.header()->letterButton(u'K')->isEnabled());
    CHECK_FALSE(page.header()->letterButton(u'Z')->isEnabled());
    CHECK_FALSE(page.jumpTo(u'Z'));

    // The grid starts below the chrome and stops above the player bar.
    VirtualGrid* grid = page.grid();
    CHECK(grid->paddingTop() == 64);
    CHECK(grid->paddingBottom() == 120);

    // Clicking a card opens that artist, by its merged id.
    grid->relayout();
    auto* card = static_cast<ArtistCard*>(grid->itemAt(3));
    REQUIRE(card);
    CHECK(card->artist().name == "Kanye West");
    emit card->clicked();
    REQUIRE(w.opened.size() == 1);
    CHECK(w.opened[0] == Dest{Dest::Kind::Artist, "k1"});
}

TEST_CASE("the artist page merges aliases, newest album first, and plays them in that order", "[artists]") {
    World w;
    // Opened from the alias: the page shows the merged identity.
    ArtistPage page(w.env, "k2", &w.root);
    page.setSize(QSizeF(1200, 800));
    page.setChrome(60, 80);
    REQUIRE(waitFor([&] { return !page.loading(); }));
    CHECK(page.error().isEmpty());
    CHECK(page.artist().artist.id == "k1");
    CHECK(page.artist().artist.name == "Kanye West");
    std::vector<std::string> albums;
    for (const Album& a : page.artist().albums) albums.push_back(a.id);
    CHECK(albums == std::vector<std::string>{"kal3", "kal1", "kal2"});

    // Play all: every album's songs in the page's order, though "ye" (first) answers last.
    emit page.playAllButton()->clicked();
    REQUIRE(waitFor([&] { return !w.player.queues.empty(); }));
    CHECK(ids(w.player.queues[0]) ==
          std::vector<std::string>{"kal3-1", "kal3-2", "kal1-1", "kal1-2", "kal2-1", "kal2-2"});

    emit page.mixButton()->clicked();
    REQUIRE(w.player.mixes.size() == 1);
    CHECK(w.player.mixes[0].seed == "k1");
    CHECK(w.player.mixes[0].type == SeedType::Artist);
    CHECK(w.player.mixes[0].label == "Kanye West");

    // A case opens its album, and its play button plays just that album.
    page.grid()->relayout();
    auto* tile = static_cast<AlbumCaseTile*>(page.grid()->itemAt(1));
    REQUIRE(tile);
    CHECK(tile->album().id == "kal1");
    emit tile->clicked();
    REQUIRE(w.opened.size() == 1);
    CHECK(w.opened[0] == Dest{Dest::Kind::Album, "kal1"});
    emit tile->playClicked();
    REQUIRE(waitFor([&] { return w.player.queues.size() == 2; }));
    CHECK(ids(w.player.queues[1]) == std::vector<std::string>{"kal1-1", "kal1-2"});
}

TEST_CASE("the artist page says when the artist can't be loaded", "[artists]") {
    World w;
    ArtistPage page(w.env, "missing", &w.root);
    page.setSize(QSizeF(1200, 800));
    REQUIRE(waitFor([&] { return !page.loading(); }));
    CHECK(page.error() == "no such artist");
    CHECK(w.player.queues.empty());
}

TEST_CASE("the page registry builds the artists pages", "[artists]") {
    World w;
    PageFactory pages = makePages(w.env);
    std::unique_ptr<Page> artists(pages(Dest{Dest::Kind::Artists, {}}, &w.root));
    CHECK(dynamic_cast<ArtistsPage*>(artists.get()));
    std::unique_ptr<Page> artist(pages(Dest{Dest::Kind::Artist, "k1"}, &w.root));
    CHECK(dynamic_cast<ArtistPage*>(artist.get()));
}
