// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/scene/virtual_list.hpp"

using namespace apollo;
using namespace apollo::ui;
using virtual_layout::Range;

TEST_CASE("list rows: only those touching the view, plus overscan, clamped", "[library]") {
    // 48 px rows, view from y 100 to 400: rows 2 (96..144) to 8 (384..432).
    CHECK(virtual_layout::rows(100, 400, 48, 1000, 0) == Range{2, 9});
    CHECK(virtual_layout::rows(100, 400, 48, 1000, 3) == Range{0, 12});
    CHECK(virtual_layout::rows(-500, 300, 48, 1000, 0) == Range{0, 7});
    CHECK(virtual_layout::rows(100, 400, 48, 5, 2) == Range{0, 5});
    CHECK(virtual_layout::rows(0, 400, 48, 0, 2) == Range{});
    CHECK(virtual_layout::rows(10000, 10400, 48, 100, 1) == Range{100, 100});
}

TEST_CASE("grid: as many columns of the minimum width as fit, stretched to fill", "[library]") {
    auto square = [](double w) { return w; };
    // 168 px tiles, 20 px gaps: 4 fit in 760 (4*168 + 3*20 = 732), 5 need 920.
    virtual_layout::Grid g = virtual_layout::grid(760, 168, 20, 26, square);
    CHECK(g.columns == 4);
    CHECK(g.tileWidth == (760 - 60) / 4.0);
    CHECK(g.stride == g.tileWidth + 26);
    CHECK(virtual_layout::grid(920, 168, 20, 26, square).columns == 5);
    CHECK(virtual_layout::grid(919, 168, 20, 26, square).columns == 4);
    // Never fewer than one column, even when narrower than a tile.
    CHECK(virtual_layout::grid(100, 168, 20, 26, square).columns == 1);
    CHECK(virtual_layout::grid(760, 168, 20, 26, [](double w) { return w + 40; }).tileHeight == g.tileWidth + 40);
}

TEST_CASE("a virtual list keeps a bounded number of rows however far it scrolls", "[library]") {
    VirtualList list;
    list.setSize(QSizeF(600, 500));
    list.setRowHeight(50);
    std::vector<int> bound(20000, -1);
    list.setDelegate([](QQuickItem* parent) { return new QQuickItem(parent); },
                     [&](QQuickItem* item, int index) { item->setProperty("index", index); });
    list.setCount(20000);
    list.relayout();
    CHECK(list.contentHeight() == 20000 * 50);
    CHECK(list.shown() == Range{0, 14});  // 10 visible + 4 overscan below

    int most = 0;
    for (double y = 0; y < list.maxOffset(); y += 173) {
        list.scrollTo(y);
        list.relayout();
        most = std::max(most, list.createdCount());
        // Every shown row shows its own index.
        const Range shown = list.shown();
        for (int i = shown.first; i < shown.last; ++i) REQUIRE(list.itemAt(i)->property("index").toInt() == i);
    }
    // 10 visible + 1 partly + 4 overscan each side.
    CHECK(most <= 20);
    list.scrollTo(list.maxOffset());
    list.relayout();
    CHECK(list.shown().last == 20000);
    CHECK(list.itemAt(19999) != nullptr);
}

TEST_CASE("a virtual list: header, paddings and ensureVisible", "[library]") {
    VirtualList list;
    list.setSize(QSizeF(400, 300));
    list.setPadding(100, 50);  // 150 px of view left for rows
    list.setRowHeight(30);
    auto* header = new QQuickItem;
    header->setImplicitHeight(60);
    list.setHeader(header);
    list.setDelegate([](QQuickItem* parent) { return new QQuickItem(parent); }, {});
    list.setCount(100);
    list.relayout();
    CHECK(list.contentHeight() == 60 + 100 * 30);
    CHECK(header->width() == 400);
    CHECK(list.itemAt(0)->y() == 60);

    list.ensureVisible(50, false);  // row 50: 1560..1590 in content; bottom must meet the viewport's 150 px
    CHECK(list.offset() == 1590 - 150);
    list.ensureVisible(10, false);
    CHECK(list.offset() == 60 + 300);
    list.ensureVisible(11, false);  // already inside: stays
    CHECK(list.offset() == 360);
}

TEST_CASE("a virtual grid shows whole rows of tiles", "[library]") {
    VirtualGrid grid;
    grid.setSize(QSizeF(760, 600));
    grid.setDelegate([](QQuickItem* parent) { return new QQuickItem(parent); }, {});
    grid.setCount(2000);
    grid.relayout();
    const virtual_layout::Grid g = grid.metrics();
    REQUIRE(g.columns == 4);
    CHECK(grid.shown().first == 0);
    CHECK(grid.shown().size() % 4 == 0);
    QQuickItem* fifth = grid.itemAt(5);
    REQUIRE(fifth);
    CHECK(fifth->x() == g.tileWidth + 20);
    CHECK(fifth->y() == g.stride);
    CHECK(grid.contentHeight() == 500 * g.stride - 26);

    int most = 0;
    for (double y = 0; y < grid.maxOffset(); y += 401) {
        grid.scrollTo(y);
        grid.relayout();
        most = std::max(most, grid.createdCount());
    }
    CHECK(most <= 4 * 6);
}

TEST_CASE("cover request sizes come in a few steps", "[library]") {
    CHECK(CoverImage::requestSize(40, 1) == 64);
    CHECK(CoverImage::requestSize(176, 1) == 192);
    CHECK(CoverImage::requestSize(176, 2) == 384);
    CHECK(CoverImage::requestSize(4000, 1) == 1024);
    CHECK(formatDuration(187) == "3:07");
    CHECK(formatDuration(0) == "0:00");
}

namespace {

/// Albums and songs in pages; counts calls and the thread they came on.
class LibraryApi : public SubsonicApi {
public:
    int albumCount = 1234;
    std::atomic<int> albumCalls = 0;
    std::atomic<int> artistCalls = 0;
    std::atomic<int> songCalls = 0;
    std::atomic<int> failuresLeft = 0;
    std::mutex mutex;
    std::vector<int> offsets;
    std::vector<Qt::HANDLE> threads;

    void ping() override {}
    std::vector<Artist> getArtists() override {
        ++artistCalls;
        return {{.id = "a1", .name = "The Weeknd", .albumCount = 3},
                {.id = "a2", .name = "Abba", .albumCount = 2},
                {.id = "a3", .name = "Weeknd, The", .albumCount = 1, .starred = true}};
    }
    ArtistWithAlbums getArtist(const std::string& id) override { return {{.id = id, .name = id}, {}}; }
    std::vector<Album> getAlbumList2(const std::string& type, int size, int offset) override {
        ++albumCalls;
        {
            std::lock_guard lock(mutex);
            offsets.push_back(offset);
            threads.push_back(QThread::currentThreadId());
        }
        if (type != "alphabeticalByName") throw ApiError{"wrong type"};
        std::vector<Album> page;
        for (int i = offset; i < std::min(albumCount, offset + size); ++i) {
            // Artist i % 3, years falling with i so the order has to change.
            page.push_back({.id = "al" + std::to_string(i), .name = "Album " + std::to_string(i),
                            .artist = "Artist " + std::to_string(i % 3), .artistId = "ar" + std::to_string(i % 3),
                            .year = 2000 - i % 50});
        }
        return page;
    }
    AlbumWithSongs getAlbum(const std::string& id) override {
        if (failuresLeft > 0) {
            --failuresLeft;
            throw ApiError{"server down"};
        }
        return {{.id = id, .name = "Album"}, {{.id = "s1", .title = "One"}}};
    }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
    std::vector<Song> searchSongs(const std::string&, int size, int offset) override {
        ++songCalls;
        std::vector<Song> page;
        // 1100 songs; the server repeats the last song of each page at the start of the next.
        const int start = offset == 0 ? 0 : offset - 1;
        for (int i = start; i < std::min(1100, start + size); ++i) page.push_back({.id = "s" + std::to_string(i)});
        return page;
    }
};

/// Runs the event loop until `done` or two seconds pass.
bool waitFor(const std::function<bool()>& done) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < 2000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return done();
}

}  // namespace

TEST_CASE("library data pages through every album, answers on the UI thread, then from memory", "[library]") {
    LibraryApi api;
    services::Executor work(2);
    LibraryData data(api, work, std::chrono::milliseconds{0});
    QObject page;

    std::vector<Album> albums;
    Qt::HANDLE answeredOn = nullptr;
    data.albums(&page, [&](const std::vector<Album>& value) {
        albums = value;
        answeredOn = QThread::currentThreadId();
    });
    REQUIRE(waitFor([&] { return !albums.empty(); }));
    CHECK(answeredOn == QThread::currentThreadId());
    CHECK(api.threads.front() != QThread::currentThreadId());
    CHECK(api.offsets == std::vector<int>{0, 500, 1000});
    CHECK(albums.size() == 1234);
    // chronologicalByArtist: each artist's albums oldest first, so the first is one of the 1951s.
    CHECK(albums.front().year == 1951);

    // Asked again: from memory, before the call returns, no server call.
    bool again = false;
    data.albums(&page, [&](const std::vector<Album>& value) { again = value.size() == 1234; });
    CHECK(again);
    CHECK(api.albumCalls == 3);

    // Invalidated: back to the server.
    data.invalidate();
    bool reloaded = false;
    data.albums(&page, [&](const std::vector<Album>&) { reloaded = true; });
    REQUIRE(waitFor([&] { return reloaded; }));
    CHECK(api.albumCalls == 6);
}

TEST_CASE("library data: requests in flight are shared, and a gone requester gets nothing", "[library]") {
    LibraryApi api;
    services::Executor work(2);
    LibraryData data(api, work, std::chrono::milliseconds{0});

    int answers = 0;
    auto* gone = new QObject;
    QObject kept;
    data.artists(gone, [&](const std::vector<Artist>&) { ++answers; });
    std::vector<Artist> artists;
    data.artists(&kept, [&](const std::vector<Artist>& value) {
        ++answers;
        artists = value;
    });
    delete gone;
    REQUIRE(waitFor([&] { return !artists.empty(); }));
    QCoreApplication::processEvents();
    CHECK(answers == 1);
    CHECK(api.artistCalls == 1);
    // Sorted ignoring "the ".
    CHECK(artists[0].name == "Abba");
    CHECK(artists[1].name == "The Weeknd");
}

TEST_CASE("library data merges aliases into one artist", "[library]") {
    const ArtistAliases aliases({{"a3", "a1"}}, {{"a1", {"a1", "a3"}}}, {{"a1", "The Weeknd"}});
    LibraryApi api;
    const std::vector<Artist> merged = mergeAliases(api.getArtists(), aliases);
    REQUIRE(merged.size() == 2);
    CHECK(merged[1].id == "a1");
    CHECK(merged[1].albumCount == 4);
    CHECK(merged[1].starred);
}

TEST_CASE("library data retries a failing call, then reports the error", "[library]") {
    LibraryApi api;
    services::Executor work(1);
    LibraryData data(api, work, std::chrono::milliseconds{0});
    QObject page;

    api.failuresLeft = 2;
    bool loaded = false;
    data.album("x", &page, [&](const AlbumWithSongs& album) { loaded = album.songs.size() == 1; });
    REQUIRE(waitFor([&] { return loaded; }));

    data.invalidate();
    api.failuresLeft = 5;
    QString error;
    data.album("x", &page, [](const AlbumWithSongs&) {}, [&](const QString& message) { error = message; });
    REQUIRE(waitFor([&] { return !error.isEmpty(); }));
    CHECK(error == "server down");
}

TEST_CASE("library data loads every song, dropping repeats across pages", "[library]") {
    LibraryApi api;
    services::Executor work(1);
    LibraryData data(api, work, std::chrono::milliseconds{0});
    QObject page;
    std::vector<int> progress;
    QObject::connect(&data, &LibraryData::songsProgress, &page, [&](int n) { progress.push_back(n); });

    std::vector<Song> songs;
    data.songs(&page, [&](const std::vector<Song>& value) { songs = value; });
    REQUIRE(waitFor([&] { return !songs.empty(); }));
    CHECK(songs.size() == 1100);
    CHECK(api.songCalls == 3);
    CHECK(progress == std::vector<int>{500, 999, 1100});
}
