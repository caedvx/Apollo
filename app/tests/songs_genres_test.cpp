// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QQuickItem>
#include <algorithm>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/songs_genres.hpp"
#include "apollo/ui/pages/songs_page.hpp"
#include "apollo/ui/pages/songs_runs.hpp"
#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

/// 600 Rock songs on 60 albums and 3 Jazz songs on one; getSongsByGenre pages through a genre's songs.
class GenreApi : public SubsonicApi {
public:
    std::vector<Song> library;
    bool hasGenres = true;
    std::mutex mutex;
    std::vector<std::string> asked;

    GenreApi() {
        for (int i = 0; i < 600; ++i) {
            library.push_back(Song{.id = "r" + std::to_string(i), .title = "Rock " + std::to_string(i),
                                   .artist = "Band", .album = "Loud " + std::to_string(i / 10),
                                   .albumId = "al-r" + std::to_string(i / 10), .track = i % 10 + 1, .genre = "Rock"});
        }
        for (int i = 0; i < 3; ++i) {
            library.push_back(Song{.id = "j" + std::to_string(i), .title = "Jazz " + std::to_string(i),
                                   .artist = "Trio", .album = "Blue", .albumId = "al-j", .track = i + 1,
                                   .genre = "Jazz"});
        }
    }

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
    std::vector<Song> searchSongs(const std::string&, int size, int offset) override {
        return slice(library, size, offset);
    }
    std::vector<Genre> getGenres() override {
        if (!hasGenres) throw ApiError{"not here"};
        return {{.name = "Rock", .songCount = 600, .albumCount = 60}, {.name = "Jazz", .songCount = 3, .albumCount = 1}};
    }
    std::vector<Song> getSongsByGenre(const std::string& genre, int count, int offset) override {
        {
            std::lock_guard lock(mutex);
            asked.push_back(genre + "@" + std::to_string(offset));
        }
        std::vector<Song> matching;
        for (const Song& s : library) {
            if (s.genre == genre) matching.push_back(s);
        }
        return slice(matching, count, offset);
    }

private:
    static std::vector<Song> slice(const std::vector<Song>& songs, int size, int offset) {
        const int end = std::min(static_cast<int>(songs.size()), offset + size);
        return offset < end ? std::vector<Song>(songs.begin() + offset, songs.begin() + end) : std::vector<Song>{};
    }
};

class NoPlayer : public services::PlayerActions {
public:
    services::PlayerState state() const override { return {}; }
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

struct Env {
    GenreApi api;
    NoPlayer player;
    services::Executor work{1};
    LibraryData library{api, work, std::chrono::milliseconds{0}};
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    QQuickItem* pages = new QQuickItem(&root);
    QQuickItem* chrome = new QQuickItem(&root);
    Backdrop backdrop{pages, chrome};
    UiContext ui{prefs, covers, backdrop, backdrop};
    PageEnv env{.ui = ui, .player = player, .api = api, .library = library, .open = [](Dest) {}, .back = [] {},
                .notice = [](QString) {}};
};

bool waitFor(const std::function<bool()>& done, int ms = 2000) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    return done();
}

}  // namespace

TEST_CASE("songs: genre chips list the server's genres and show one genre's songs", "[songs]") {
    Env e;
    SongsPage page(e.env, &e.root);
    page.setSize(QSizeF(1000, 700));
    REQUIRE(waitFor([&] { return page.arrangement().ordered.size() == 603; }));
    REQUIRE(waitFor([&] { return page.findChild<GenreChips*>() != nullptr; }));
    auto* chips = page.findChild<GenreChips*>();
    CHECK(page.genres().size() == 2);
    REQUIRE(chips->chip(QString()));
    REQUIRE(chips->chip(QStringLiteral("Rock")));
    REQUIRE(chips->chip(QStringLiteral("Jazz")));
    // The chips sit under the title row, inside the header's padding, and push the songs down.
    CHECK(chips->x() == 14);
    CHECK(chips->y() > 40);
    CHECK(page.list()->paddingTop() > chips->y() + chips->height());

    emit chips->chip(QStringLiteral("Jazz"))->clicked();
    CHECK(page.genre() == QStringLiteral("Jazz"));
    CHECK(page.arrangement().ordered.empty());
    REQUIRE(waitFor([&] { return page.subtitle() == QStringLiteral("3 songs"); }));
    CHECK(page.arrangement().ordered.size() == 3);
    CHECK(page.arrangement().runs.size() == 1);

    // A genre bigger than a page is asked for page by page.
    emit chips->chip(QStringLiteral("Rock"))->clicked();
    REQUIRE(waitFor([&] { return page.subtitle() == QStringLiteral("600 songs"); }));
    {
        std::lock_guard lock(e.api.mutex);
        CHECK(e.api.asked == std::vector<std::string>{"Jazz@0", "Rock@0", "Rock@500"});
    }

    // All again: every song, from memory.
    emit chips->chip(QString())->clicked();
    CHECK(page.genre().isEmpty());
    CHECK(page.subtitle() == QStringLiteral("603 songs"));
}

TEST_CASE("songs: no genres from the server, no chips", "[songs]") {
    Env e;
    e.api.hasGenres = false;
    SongsPage page(e.env, &e.root);
    page.setSize(QSizeF(1000, 700));
    REQUIRE(waitFor([&] { return page.arrangement().ordered.size() == 603; }));
    QCoreApplication::processEvents();
    CHECK(page.genres().empty());
    CHECK(page.findChild<GenreChips*>() == nullptr);
}

TEST_CASE("genre chips scroll sideways within their width", "[songs]") {
    std::vector<Genre> genres;
    for (int i = 0; i < 30; ++i) genres.push_back({.name = "Genre " + std::to_string(i), .songCount = i});
    GenreChips chips(genres, QStringLiteral("Genre 3"));
    chips.setWidth(300);
    CHECK(chips.implicitHeight() > 0);
    chips.scrollTo(-20);
    CHECK(chips.offset() == 0);
    chips.scrollTo(1e6);
    const double end = chips.offset();
    CHECK(end > 0);
    // Wider, so less is hidden: the offset is pulled back.
    chips.setWidth(600);
    CHECK(chips.offset() == end - 300);

    QString picked = QStringLiteral("none");
    QObject::connect(&chips, &GenreChips::picked, [&](const QString& g) { picked = g; });
    emit chips.chip(QStringLiteral("Genre 7"))->clicked();
    CHECK(picked == QStringLiteral("Genre 7"));
}

TEST_CASE("a reused song row fits its new title", "[songs]") {
    Env e;
    RunTrack row(e.ui, &e.root);
    row.setSize(QSizeF(800, RunTrack::HEIGHT));
    row.setSong(Song{.id = "a", .title = "Su"});
    row.setSong(Song{.id = "b", .title = "Summer Tide Velvet Echoes"});
    Text* title = nullptr;
    for (Text* t : row.findChildren<Text*>()) {
        if (t->text() == QStringLiteral("Summer Tide Velvet Echoes")) title = t;
    }
    REQUIRE(title);
    CHECK(title->width() == title->implicitWidth());
}
