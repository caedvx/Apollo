// SPDX-License-Identifier: AGPL-3.0-or-later
// The Playlists, Playlist and Favourites pages inside the real shell, on fake data with real covers from
// ~/.cache/apollo/covers (read only), for GPU captures.
// Usage: apollo-demo-collections [--capture FILE] [--page playlists|playlist|favourites] [--tab songs|albums|artists]
//          [--menu] [--error] [--empty] [--width N]
//   --menu   opens the right-click menu on the second card or song tile before capturing
//   --error  the server fails every call; --empty  it has no playlists and no favourites
#include <QDir>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <clocale>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/favourites_page.hpp"
#include "apollo/ui/pages/playlist_page.hpp"
#include "apollo/ui/pages/playlists_page.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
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
    void playQueue(const std::vector<Song>& songs, int index) override {
        s.queue = songs;
        s.index = index;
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

const char* const WORDS[] = {"Midnight", "Glass",  "Orbit",  "Static", "Velvet", "Hollow", "Neon",  "Paper",
                             "Silver",   "Echoes", "Summer", "Atlas",  "Ghost",  "Signal", "Ember", "Tide"};

std::string words(int seed, int count) {
    std::string out;
    for (int i = 0; i < count; ++i) out += (i ? " " : "") + std::string(WORDS[(seed * 7 + i * 5 + seed / 16) % 16]);
    return out;
}

/// A library made up on the spot; the covers are the files in the cover cache.
class DemoApi : public SubsonicApi {
public:
    DemoApi(QStringList covers, bool fail, bool empty) : covers_(std::move(covers)), fail_(fail), empty_(empty) {
        for (int i = 0; i < 300; ++i) {
            library_.push_back(Song{.id = "s" + std::to_string(i), .title = words(i * 3 + 1, 1 + i % 3),
                                    .artist = "Artist " + std::to_string(i % 23), .artistId = "ar" + std::to_string(i % 23),
                                    .album = words(i / 10, 2), .albumId = "al" + std::to_string(i / 10),
                                    .coverArt = cover(i / 10), .durationSec = 120 + (i * 37) % 240, .track = i % 10 + 1,
                                    .starred = i % 9 == 0});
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

    std::vector<Playlist> getPlaylists() override {
        check();
        std::vector<Playlist> out;
        if (empty_) return out;
        const char* names[] = {"Road trip", "Auto DJ: buried", "Late night", "Focus", "Running", "Sunday morning",
                               "Old favourites", "Discoveries", "Rainy days", "Party"};
        for (int i = 0; i < 10; ++i) {
            const auto songs = songsOf(i);
            int seconds = 0;
            for (const Song& s : songs) seconds += s.durationSec.value_or(0);
            out.push_back(Playlist{.id = "p" + std::to_string(i), .name = names[i],
                                   .songCount = static_cast<int>(songs.size()), .durationSec = seconds,
                                   .coverArt = i == 3 ? std::nullopt : cover(i * 3 + 1)});
        }
        return out;
    }
    PlaylistWithSongs getPlaylist(const std::string& id) override {
        check();
        for (const Playlist& p : getPlaylists()) {
            if (p.id == id) return {p, songsOf(std::stoi(id.substr(1)))};
        }
        throw ApiError{"no such playlist"};
    }
    Starred getStarred() override {
        check();
        Starred out;
        if (empty_) return out;
        for (const Song& s : library_) {
            if (s.starred) out.songs.push_back(s);
        }
        for (int i = 0; i < 14; ++i) {
            out.albums.push_back(Album{.id = "al" + std::to_string(i * 2), .name = words(i * 2, 2),
                                       .artist = "Artist " + std::to_string(i), .coverArt = cover(i * 2),
                                       .year = 1971 + i * 3, .starred = true});
        }
        for (int i = 0; i < 9; ++i) {
            out.artists.push_back(Artist{.id = "ar" + std::to_string(i), .name = "Artist " + std::to_string(i),
                                         .coverArt = cover(i * 5 + 2), .albumCount = 1 + i % 4, .starred = true});
        }
        return out;
    }

private:
    void check() const {
        if (fail_) throw ApiError{"Connection refused"};
    }
    std::optional<std::string> cover(int i) const {
        if (covers_.isEmpty()) return std::nullopt;
        return covers_[i % covers_.size()].toStdString();
    }
    std::vector<Song> songsOf(int playlist) const {
        std::vector<Song> out;
        const int count = 6 + (playlist * 13) % 40;
        for (int i = 0; i < count; ++i) out.push_back(library_[static_cast<size_t>((playlist * 31 + i * 7) % library_.size())]);
        return out;
    }

    QStringList covers_;
    bool fail_;
    bool empty_;
    std::vector<Song> library_;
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
    auto has = [&](const char* flag) { return args.contains(QLatin1StringView(flag)); };

    QStringList covers;
    for (const QFileInfo& file :
         QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"al-*.jpg"}, QDir::Files, QDir::Name)) {
        covers << file.absoluteFilePath();
    }

    DemoApi api(covers, has("--error"), has("--empty"));
    services::Executor work(2);
    LibraryData library(api, work);
    FakePlayer player;
    player.s.volume = 0;
    FileCovers coverLoader;
    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, false);

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);

    AppShell shell(glass, coverLoader, player, ShellLayout::TopBar);
    shell.setParentItem(window.contentItem());
    const double fixedWidth = value("--width").toDouble();
    auto size = [&] {
        const QSizeF room = window.contentItem()->size();
        shell.setSize(QSizeF(fixedWidth > 0 ? fixedWidth : room.width(), room.height()));
    };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);
    shell.setClip(true);

    PageEnv env{.ui = shell.ui(),
                .player = player,
                .api = api,
                .library = library,
                .open = [&shell](Dest dest) { shell.open(dest); },
                .back = [&shell] { shell.back(); },
                .notice = [&shell](const QString& text) { shell.showNotice(text); },
                .shell = &shell};
    shell.setPageFactory(makePages(env));

    const QString page = value("--page").isEmpty() ? QStringLiteral("playlists") : value("--page");
    if (page == "favourites") {
        shell.root(Dest{Dest::Kind::Favourites, {}});
    } else {
        shell.root(Dest{Dest::Kind::Playlists, {}});
        if (page == "playlist") shell.open(Dest{Dest::Kind::Playlist, QStringLiteral("p2")});
    }
    // Something playing, so the playing mark shows and the ambient cover glows.
    QTimer::singleShot(100, &shell, [&] {
        library.playlist(QStringLiteral("p2"), &shell, [&](const PlaylistWithSongs& list) {
            if (list.songs.size() > 2) player.playQueue(list.songs, 2);
        });
    });

    window.show();
    size();

    if (const QString tab = value("--tab"); !tab.isEmpty()) {
        QTimer::singleShot(600, &shell, [&, tab] {
            if (auto* fav = shell.findChild<FavouritesPage*>()) {
                fav->setTab(tab == "albums" ? FavouritesPage::Tab::Albums
                            : tab == "artists" ? FavouritesPage::Tab::Artists
                                               : FavouritesPage::Tab::Songs);
            }
        });
    }
    if (has("--menu")) {
        QTimer::singleShot(1100, &shell, [&] {
            QQuickItem* target = nullptr;
            if (auto* lists = shell.findChild<PlaylistsPage*>()) target = lists->grid()->itemAt(1);
            if (auto* one = shell.findChild<PlaylistPage*>()) target = one->list()->itemAt(1);
            if (auto* fav = shell.findChild<FavouritesPage*>()) target = fav->songs()->itemAt(1);
            if (!target) return;
            const QPointF at = target->mapToScene(QPointF(target->width() * 0.5, target->height() * 0.5));
            emit static_cast<ContextPressable*>(target)->contextRequested(at);
        });
    }
    if (const QString capture = value("--capture"); !capture.isEmpty()) {
        // A failing call is tried three times (0.8 s, then 1.6 s apart) before the error shows.
        QTimer::singleShot(has("--error") ? 4500 : 2000, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
