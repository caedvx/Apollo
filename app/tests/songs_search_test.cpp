// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QQuickItem>
#include <atomic>
#include <mutex>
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
#include "apollo/ui/pages/search_page.hpp"
#include "apollo/ui/pages/songs_order.hpp"
#include "apollo/ui/pages/songs_page.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

Song song(const std::string& id, const std::string& artist, const std::string& album, int track, int year = 2000,
          int disc = 1) {
    return Song{.id = id, .title = "Title " + id, .artist = artist, .album = album, .albumId = "al-" + album,
                .track = track, .discNumber = disc, .year = year};
}

std::vector<std::string> ids(const std::vector<Song>& songs) {
    std::vector<std::string> out;
    for (const Song& s : songs) out.push_back(s.id);
    return out;
}

/// A library of `songs` served in pages, and search3 answers that count their calls.
class FakeApi : public SubsonicApi {
public:
    std::vector<Song> library;
    std::atomic<int> searchCalls = 0;
    std::atomic<bool> failSearch = false;
    std::mutex mutex;
    std::vector<std::string> queries;

    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string&) override { throw ApiError{"unused"}; }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string& query, int, int, int) override {
        ++searchCalls;
        {
            std::lock_guard lock(mutex);
            queries.push_back(query);
        }
        if (failSearch) throw ApiError{"server down"};
        if (query == "zzz") return {};
        return SearchResult{
            .artists = {{.id = "ar1", .name = "The Beatles", .albumCount = 13}},
            .albums = {{.id = "al1", .name = "Abbey Road", .artist = "The Beatles", .year = 1969},
                       {.id = "al2", .name = "Revolver", .artist = "The Beatles", .year = 1966}},
            .songs = {song("q1", "The Beatles", "Abbey Road", 1), song("q2", "The Beatles", "Abbey Road", 2),
                      song("q3", "The Beatles", "Revolver", 1)},
        };
    }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
    std::vector<Song> searchSongs(const std::string&, int size, int offset) override {
        std::vector<Song> page;
        for (int i = offset; i < std::min(static_cast<int>(library.size()), offset + size); ++i) page.push_back(library[static_cast<size_t>(i)]);
        return page;
    }
};

class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    std::vector<std::vector<Song>> queues;
    std::vector<int> starts;

    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>& songs, int startIndex) override {
        queues.push_back(songs);
        starts.push_back(startIndex);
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

/// Everything a page needs, with fakes behind it and no shell (the page hosts its own header).
struct Env {
    FakeApi api;
    FakePlayer player;
    services::Executor work{1};
    LibraryData library{api, work, std::chrono::milliseconds{0}};
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    QQuickItem* pages = new QQuickItem(&root);
    QQuickItem* chrome = new QQuickItem(&root);
    Backdrop backdrop{pages, chrome};
    UiContext ui{prefs, covers, backdrop, backdrop};
    std::vector<Dest> opened;
    PageEnv env{.ui = ui, .player = player, .api = api, .library = library,
                .open = [this](Dest d) { opened.push_back(d); }, .back = [] {}, .notice = [](QString) {}};
};

bool waitFor(const std::function<bool()>& done, int ms = 2000) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    return done();
}

void pump(int ms) {
    waitFor([] { return false; }, ms);
}

/// Types into the search field the way a keyboard does: key events on Qt's text input inside it.
void typeInto(SearchPage& page, const QString& text) {
    auto* field = page.findChild<TextField*>(QStringLiteral("searchField"));
    REQUIRE(field);
    QQuickItem* input = nullptr;
    for (QQuickItem* child : field->childItems()) {
        if (QByteArray(child->metaObject()->className()) == "QQuickTextInput") input = child;
    }
    REQUIRE(input);
    for (QChar c : text) {
        QKeyEvent press(QEvent::KeyPress, c.toUpper().unicode(), Qt::NoModifier, QString(c));
        QCoreApplication::sendEvent(input, &press);
    }
}

}  // namespace

TEST_CASE("songs sort by artist, then each album keeps its songs together in track order", "[songs]") {
    // A compilation (al-Mix) credits two artists; it stays one run, placed where its first song falls.
    const std::vector<Song> songs{
        song("m2", "Zed", "Mix", 2),        song("b1", "Beta", "Second", 1), song("a2", "alpha", "First", 2),
        song("m1", "Alpha", "Mix", 1),      song("a1", "Alpha", "First", 1), song("b2", "Beta", "Second", 2, 2000, 0),
    };
    const SongsArrangement by = arrangeSongs(songs, SongSort::Artist);
    // Artist, case-insensitive: alpha/First (a1, a2), Alpha/Mix (m1, then m2 pulled up from Zed), Beta/Second (disc 0
    // first).
    CHECK(ids(by.ordered) == std::vector<std::string>{"a1", "a2", "m1", "m2", "b2", "b1"});
    REQUIRE(by.lines.size() == 6 + 3);
    CHECK(by.lines[0] == SongsLine{.heading = true, .song = 0, .runStart = 0, .runSize = 2});
    CHECK(by.lines[1] == SongsLine{.heading = false, .song = 0, .runStart = 0, .runSize = 2});
    CHECK(by.lines[3] == SongsLine{.heading = true, .song = 2, .runStart = 2, .runSize = 2});
    CHECK(by.lines[6] == SongsLine{.heading = true, .song = 4, .runStart = 4, .runSize = 2});

    // Album order: First, Mix, Second.
    CHECK(ids(arrangeSongs(songs, SongSort::Album).ordered) == std::vector<std::string>{"a1", "a2", "m1", "m2", "b2", "b1"});
    // Year, newest first.
    std::vector<Song> years{song("o", "A", "Old", 1, 1970), song("n", "B", "New", 1, 2020), song("u", "C", "None", 1, 0)};
    years[2].year.reset();
    CHECK(ids(arrangeSongs(years, SongSort::Year).ordered) == std::vector<std::string>{"n", "o", "u"});
    CHECK(arrangeSongs({}, SongSort::Artist).lines.empty());
}

TEST_CASE("the songs page loads the library, plays the list from a song, an album from its heading", "[songs]") {
    Env e;
    for (int i = 0; i < 1200; ++i) {
        e.api.library.push_back(song("s" + std::to_string(i), "Artist " + std::to_string(i / 100),
                                     "Album " + std::to_string(i / 10), i % 10 + 1));
    }

    SongsPage page(e.env, &e.root);
    page.setSize(QSizeF(1000, 700));
    page.setChrome(60, 80);
    CHECK(page.subtitle().endsWith(QStringLiteral("…")));
    REQUIRE(waitFor([&] { return page.arrangement().ordered.size() == 1200; }));
    CHECK(page.subtitle() == QStringLiteral("1200 songs"));
    CHECK(page.arrangement().lines.size() == 1200 + 120);
    // Room for the chrome and the header above the first row.
    CHECK(page.list()->paddingTop() > 60);
    CHECK(page.list()->paddingBottom() == 40 + 80);

    page.list()->relayout();
    // Line 0 heads Album 0; line 3 is its third song.
    auto* heading = page.findChild<QQuickItem*>(QStringLiteral("run:al-Album 0"));
    REQUIRE(heading);
    auto* row = page.findChild<SongRow*>(QStringLiteral("song:s2"));
    REQUIRE(row);
    CHECK(row->isVisible());

    emit row->clicked();
    REQUIRE(e.player.queues.size() == 1);
    CHECK(e.player.queues[0].size() == 1200);
    CHECK(e.player.queues[0][static_cast<size_t>(e.player.starts[0])].id == "s2");
    CHECK(e.player.starts[0] == 2);

    emit static_cast<Pressable*>(heading)->clicked();
    REQUIRE(e.player.queues.size() == 2);
    CHECK(ids(e.player.queues[1]).size() == 10);
    CHECK(e.player.queues[1].front().id == "s0");
    CHECK(e.player.starts[1] == 0);

    // Sorting again keeps every song.
    page.setSort(SongSort::Year);
    CHECK(page.arrangement().ordered.size() == 1200);
}

TEST_CASE("the songs page reports a failed load and retries", "[songs]") {
    class Failing : public FakeApi {
    public:
        std::atomic<bool> fail = true;
        std::vector<Song> searchSongs(const std::string& q, int size, int offset) override {
            if (fail) throw ApiError{"down"};
            return FakeApi::searchSongs(q, size, offset);
        }
    };
    Failing api;
    api.library = {song("x", "A", "B", 1)};
    Env e;
    LibraryData library(api, e.work, std::chrono::milliseconds{0});
    PageEnv failing{.ui = e.ui, .player = e.player, .api = api, .library = library, .open = [](Dest) {},
                    .back = [] {}, .notice = [](QString) {}};
    SongsPage page(failing, &e.root);
    REQUIRE(waitFor([&] { return page.subtitle().contains(QStringLiteral("couldn't load")); }));
    CHECK(page.subtitle() == QStringLiteral("0 songs · some couldn't load"));
    api.fail = false;
    library.invalidate();  // what Retry does after a failure: ask again
    REQUIRE(waitFor([&] { return page.subtitle() == QStringLiteral("1 songs"); }));
}

TEST_CASE("search waits for typing to pause, then shows the results", "[search]") {
    Env e;
    SearchPage page(e.env, &e.root);
    page.setSize(QSizeF(1000, 700));
    CHECK(page.message() == QStringLiteral("Type to search your library."));

    typeInto(page, QStringLiteral("bea"));
    CHECK(page.query() == QStringLiteral("bea"));
    // Keys 100 ms apart keep pushing the search back.
    pump(100);
    typeInto(page, QStringLiteral("t"));
    pump(150);
    CHECK(e.api.searchCalls == 0);
    REQUIRE(waitFor([&] { return page.result().has_value(); }));
    CHECK(e.api.searchCalls == 1);
    CHECK(e.api.queries == std::vector<std::string>{"beat"});
    CHECK(page.message().isEmpty());

    // An artist opens its page, an album its page.
    auto* artist = page.findChild<Pressable*>(QStringLiteral("artist:ar1"));
    REQUIRE(artist);
    emit artist->clicked();
    auto* album = page.findChild<AlbumTile*>(QStringLiteral("album:al2"));
    REQUIRE(album);
    emit album->clicked();
    REQUIRE(e.opened.size() == 2);
    CHECK(e.opened[0] == Dest{Dest::Kind::Artist, QStringLiteral("ar1")});
    CHECK(e.opened[1] == Dest{Dest::Kind::Album, QStringLiteral("al2")});

    // A song plays the found songs from itself.
    auto* row = page.findChild<SongRow*>(QStringLiteral("song:q2"));
    REQUIRE(row);
    emit row->clicked();
    REQUIRE(e.player.queues.size() == 1);
    CHECK(ids(e.player.queues[0]) == std::vector<std::string>{"q1", "q2", "q3"});
    CHECK(e.player.starts[0] == 1);

    // Escape in the field clears the query and the results at once.
    auto* bar = page.findChild<QQuickItem*>(QStringLiteral("searchBar"));
    REQUIRE(bar);
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    escape.ignore();
    QCoreApplication::sendEvent(bar, &escape);
    CHECK(escape.isAccepted());
    CHECK(page.query().isEmpty());
    CHECK_FALSE(page.result().has_value());
    CHECK(page.message() == QStringLiteral("Type to search your library."));
    // With nothing left to clear, Escape goes on to the shell.
    QKeyEvent again(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    again.ignore();
    QCoreApplication::sendEvent(bar, &again);
    CHECK_FALSE(again.isAccepted());
}

TEST_CASE("search: emptying the field cancels a pending search; nothing found and failures say so", "[search]") {
    Env e;
    SearchPage page(e.env, &e.root);
    page.setSize(QSizeF(800, 600));

    page.setQuery(QStringLiteral("abc"));
    page.setQuery(QString());
    pump(SearchPage::DEBOUNCE_MS + 150);
    CHECK(e.api.searchCalls == 0);

    page.setQuery(QStringLiteral("zzz"));
    REQUIRE(waitFor([&] { return page.result().has_value(); }));
    CHECK(page.message() == QStringLiteral("Nothing for “zzz”"));

    e.api.failSearch = true;
    page.setQuery(QStringLiteral("down"));
    REQUIRE(waitFor([&] { return page.message().startsWith(QStringLiteral("Search failed")); }));
    CHECK(page.message() == QStringLiteral("Search failed: server down"));
}
