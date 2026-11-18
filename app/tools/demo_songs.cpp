// SPDX-License-Identifier: AGPL-3.0-or-later
// The Songs and Search pages inside the real shell, on a made-up library whose covers are files from
// ~/.cache/apollo/covers (read only), for GPU captures.
// Usage: apollo-demo-songs [--capture FILE] [--root songs|search] [--query TEXT] [--scroll PX] [--sort N] [--slow]
//                          [--genre NAME] [--no-genres]
//   --query  types TEXT into Search (after the page appears)
//   --scroll scrolls the song list down by PX (past 40 the header steps aside)
//   --sort   0 artist, 1 album, 2 year
//   --slow   the library takes two seconds to load, to see the running count
//   --genre  picks that genre chip
//   --no-genres  the server lists no genres, so there are no chips
#include <QDir>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QThread>
#include <QTimer>
#include <algorithm>
#include <clocale>
#include <functional>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/search_page.hpp"
#include "apollo/ui/pages/songs_page.hpp"
#include "apollo/ui/pages/songs_runs.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/page_registry.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>& songs, int start) override {
        s.queue = songs;
        s.index = start;
        emit stateChanged();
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

/// Covers are files: the id is a path. Read and decoded on a worker.
class FileCovers : public CoverLoader {
public:
    QImage get(const QString& coverArt, int) override {
        if (auto it = images_.constFind(coverArt); it != images_.constEnd()) return *it;
        if (pending_.contains(coverArt)) return {};
        pending_.insert(coverArt);
        work_.post([this, coverArt] {
            QImage image(coverArt);
            QMetaObject::invokeMethod(this, [this, coverArt, image] {
                images_.insert(coverArt, image);
                emit loaded(coverArt);
            }, Qt::QueuedConnection);
        });
        return {};
    }

private:
    QHash<QString, QImage> images_;
    QSet<QString> pending_;
    services::Executor work_;
};

const char* const ARTISTS[] = {"Arctic Monkeys", "Beach House", "The Beatles", "Big Thief", "Bon Iver", "Cocteau Twins",
                               "Daft Punk", "Fleetwood Mac", "Frank Ocean", "Kate Bush", "Radiohead", "Slowdive"};
const char* const GENRES[] = {"Indie Rock", "Dream Pop", "Rock", "Electronic", "Folk", "R&B", "Shoegaze", "Art Pop",
                               "Alternative", "Soul", "Synth-pop", "Post-rock", "Ambient", "Jazz"};
const char* const WORDS[] = {"Midnight", "Glass",  "Orbit",  "Static", "Velvet", "Hollow", "Neon",  "Paper",
                             "Silver",   "Echoes", "Summer", "Atlas",  "Ghost",  "Signal", "Ember", "Tide"};

std::string words(int seed, int count) {
    std::string out;
    for (int i = 0; i < count; ++i) out += std::string(i ? " " : "") + WORDS[(seed * 7 + i * 5 + seed / 16) % 16];
    return out;
}

/// 60 albums of 8 to 14 songs, covers from the cache; search3 matches names containing the query.
class DemoApi : public SubsonicApi {
public:
    std::vector<Song> library;
    std::vector<Album> albums;
    std::vector<Artist> artists;
    bool slow = false;
    bool genres = true;

    explicit DemoApi(const QStringList& covers) {
        for (int a = 0; a < 12; ++a) {
            artists.push_back({.id = "ar" + std::to_string(a), .name = ARTISTS[a],
                               .coverArt = covers.isEmpty() ? std::nullopt : std::optional(covers[(a * 5) % covers.size()].toStdString()),
                               .albumCount = 5});
        }
        for (int i = 0; i < 60; ++i) {
            const Artist& artist = artists[static_cast<size_t>(i % 12)];
            Album album{.id = "al" + std::to_string(i), .name = words(i, 1 + i % 3), .artist = artist.name,
                        .artistId = artist.id, .year = 1969 + (i * 7) % 55};
            if (!covers.isEmpty() && i % 17 != 5) album.coverArt = covers[i % covers.size()].toStdString();
            albums.push_back(album);
            for (int t = 1; t <= 8 + i % 7; ++t) {
                library.push_back(Song{.id = "s" + std::to_string(i) + "-" + std::to_string(t),
                                       .title = words(i * 13 + t, 1 + t % 3), .artist = album.artist,
                                       .artistId = album.artistId, .album = album.name, .albumId = album.id,
                                       .coverArt = album.coverArt, .durationSec = 120 + (i * 31 + t * 17) % 240,
                                       .track = t, .discNumber = 1, .starred = (i + t) % 11 == 0,
                                       .genre = GENRES[(i * 3 + t / 6) % 14], .year = album.year});
            }
        }
    }

    void ping() override {}
    std::vector<Artist> getArtists() override { return artists; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string&) override { throw ApiError{"unused"}; }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string& query, int artistCount, int albumCount, int songCount) override {
        const QString q = QString::fromStdString(query);
        auto has = [&](const std::string& text) { return QString::fromStdString(text).contains(q, Qt::CaseInsensitive); };
        SearchResult r;
        for (const Artist& a : artists) if (has(a.name) && static_cast<int>(r.artists.size()) < artistCount) r.artists.push_back(a);
        for (const Album& a : albums) {
            if ((has(a.name) || has(*a.artist)) && static_cast<int>(r.albums.size()) < albumCount) r.albums.push_back(a);
        }
        for (const Song& s : library) {
            if ((has(s.title) || has(*s.artist)) && static_cast<int>(r.songs.size()) < songCount) r.songs.push_back(s);
        }
        return r;
    }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
    std::vector<Genre> getGenres() override {
        if (!genres) throw ApiError{"no genres"};
        std::vector<Genre> out;
        for (const char* name : GENRES) {
            Genre g{.name = name};
            for (const Song& s : library) g.songCount += s.genre == g.name ? 1 : 0;
            out.push_back(g);
        }
        std::ranges::stable_sort(out, std::greater{}, &Genre::songCount);
        return out;
    }
    std::vector<Song> getSongsByGenre(const std::string& genre, int count, int offset) override {
        if (slow) QThread::msleep(400);
        std::vector<Song> matching;
        for (const Song& s : library) {
            if (s.genre == genre) matching.push_back(s);
        }
        std::vector<Song> page;
        for (int i = offset; i < std::min(static_cast<int>(matching.size()), offset + count); ++i) {
            page.push_back(matching[static_cast<size_t>(i)]);
        }
        return page;
    }
    std::vector<Song> searchSongs(const std::string&, int size, int offset) override {
        if (slow) QThread::msleep(400);
        std::vector<Song> page;
        for (int i = offset; i < std::min(static_cast<int>(library.size()), offset + size); ++i) {
            page.push_back(library[static_cast<size_t>(i)]);
        }
        return page;
    }
};

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    const QStringList args = app.arguments();
    auto value = [&](const char* flag) {
        qsizetype at = args.indexOf(QLatin1StringView(flag));
        return at >= 0 && at + 1 < args.size() ? args[at + 1] : QString();
    };

    QStringList covers;
    for (const QFileInfo& file : QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"*.jpg"}, QDir::Files, QDir::Name)) {
        covers << file.absoluteFilePath();
    }

    DemoApi api(covers);
    api.slow = args.contains(QStringLiteral("--slow"));
    api.genres = !args.contains(QStringLiteral("--no-genres"));
    services::Executor work(2);
    LibraryData library(api, work);
    FakePlayer player;
    // Something from the library playing, so its row shows the playing mark.
    player.s.queue = {api.library[5]};
    player.s.index = 0;
    player.s.durationMs = 200'000;
    FileCovers files;
    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, false);

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);

    AppShell shell(glass, files, player, ShellLayout::TopBar);
    shell.setParentItem(window.contentItem());
    auto size = [&] { shell.setSize(window.contentItem()->size()); };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);

    PageEnv env{.ui = shell.ui(), .player = player, .api = api, .library = library,
                .open = [&shell](Dest dest) { shell.open(dest); }, .back = [&shell] { shell.back(); },
                .notice = [&shell](QString text) { shell.showNotice(text); }, .shell = &shell};
    shell.setPageFactory(makePages(env));
    const bool search = value("--root") == "search";
    shell.root(Dest{search ? Dest::Kind::Search : Dest::Kind::Songs, {}});

    window.show();
    size();

    if (const QString query = value("--query"); !query.isEmpty()) {
        QTimer::singleShot(300, &shell, [&shell, query] {
            if (auto* page = shell.findChild<SearchPage*>()) page->setQuery(query);
        });
    }
    const int sort = value("--sort").toInt();
    const double scroll = value("--scroll").toDouble();
    const QString genre = value("--genre");
    QTimer::singleShot(500, &shell, [&shell, sort, scroll, genre] {
        auto* page = shell.findChild<SongsPage*>();
        if (!page) return;
        page->setSort(static_cast<SongSort>(sort));
        page->setGenre(genre);
        if (scroll > 0) page->list()->scrollTo(scroll);
    });

    if (const QString capture = value("--capture"); !capture.isEmpty()) {
        QTimer::singleShot(api.slow ? 1200 : 1800, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
