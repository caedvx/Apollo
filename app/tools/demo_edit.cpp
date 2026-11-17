// SPDX-License-Identifier: AGPL-3.0-or-later
// Playlist editing, the dialogs and the rating stars inside the real shell, on a made-up library kept in memory (no
// server is touched) with real covers from ~/.cache/apollo/covers (read only), for GPU captures.
// Usage: apollo-demo-edit [--capture FILE] [--scene playlist|album|songs|new|rename|delete|add|add-album|menu|edited]
//   playlist   a playlist with Rename and Delete       album   an album: header stars, rated rows
//   songs      the Songs page with rated rows          new     Playlists with the New playlist dialog
//   rename     the Rename dialog                       delete  the delete confirmation
//   add        Add to playlist… from a song's menu     add-album  the same for a whole album
//   menu       a playlist row's menu (Move up, Move down, Remove from playlist)
//   edited     after moving, removing and renaming (the list, the facts and the notice)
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
#include <mutex>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/dialog.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/playlist_page.hpp"
#include "apollo/ui/pages/playlists_page.hpp"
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

/// A library made up on the spot and edited in memory, the way a server would.
class DemoApi : public SubsonicApi {
public:
    explicit DemoApi(QStringList covers) : covers_(std::move(covers)) {
        for (int i = 0; i < 120; ++i) {
            std::optional<int> rating;
            if (i % 4 == 1) rating = 1 + i % 5;
            songs_.push_back(Song{.id = "s" + std::to_string(i), .title = words(i * 3 + 1, 1 + i % 3),
                                  .artist = "Artist " + std::to_string(i % 11), .artistId = "ar" + std::to_string(i % 11),
                                  .album = words(i / 10, 2), .albumId = "al" + std::to_string(i / 10),
                                  .coverArt = cover(i / 10), .durationSec = 120 + (i * 37) % 240, .track = i % 10 + 1,
                                  .starred = i % 7 == 0, .userRating = rating});
        }
        const char* names[] = {"Road trip", "Late night", "Focus", "Running", "Sunday morning", "Discoveries"};
        for (int p = 0; p < 6; ++p) {
            Entry entry{.playlist = Playlist{.id = "p" + std::to_string(p), .name = names[p],
                                             .coverArt = cover(p * 3 + 1)}};
            for (int i = 0; i < 6 + p * 3; ++i) entry.ids.push_back("s" + std::to_string((p * 31 + i * 7) % 120));
            lists_.push_back(std::move(entry));
        }
    }

    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string& id) override {
        const int n = std::stoi(id.substr(2));
        AlbumWithSongs out{Album{.id = id, .name = words(n, 2), .artist = "Artist 3", .artistId = "ar3",
                                 .coverArt = cover(n), .year = 1994, .songCount = 10, .userRating = 4}};
        for (const Song& s : songs_) {
            if (s.albumId == id) out.songs.push_back(s);
        }
        return out;
    }
    Song getSong(const std::string& id) override { return find(id); }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
    std::vector<Song> searchSongs(const std::string&, int size, int offset) override {
        std::vector<Song> out;
        for (int i = offset; i < std::min<int>(offset + size, static_cast<int>(songs_.size())); ++i) out.push_back(songs_[i]);
        return out;
    }

    std::vector<Playlist> getPlaylists() override {
        std::lock_guard lock(mutex_);
        std::vector<Playlist> out;
        for (const Entry& e : lists_) out.push_back(summary(e));
        return out;
    }
    PlaylistWithSongs getPlaylist(const std::string& id) override {
        std::lock_guard lock(mutex_);
        for (const Entry& e : lists_) {
            if (e.playlist.id != id) continue;
            PlaylistWithSongs out{summary(e), {}};
            for (const std::string& songId : e.ids) out.songs.push_back(find(songId));
            return out;
        }
        throw ApiError{"no such playlist"};
    }
    void createPlaylist(const std::string& name, const std::vector<std::string>& ids) override {
        std::lock_guard lock(mutex_);
        lists_.push_back(Entry{.playlist = Playlist{.id = "p" + std::to_string(lists_.size() + 10), .name = name}, .ids = ids});
    }
    void replacePlaylistSongs(const std::string& id, const std::vector<std::string>& ids) override {
        std::lock_guard lock(mutex_);
        entry(id).ids = ids;
    }
    void updatePlaylist(const std::string& id, const UpdatePlaylist& u) override {
        std::lock_guard lock(mutex_);
        Entry& e = entry(id);
        if (u.name) e.playlist.name = *u.name;
        for (int index : u.removeIndexes) e.ids.erase(e.ids.begin() + index);
        e.ids.insert(e.ids.end(), u.add.begin(), u.add.end());
    }
    void deletePlaylist(const std::string& id) override {
        std::lock_guard lock(mutex_);
        std::erase_if(lists_, [&](const Entry& e) { return e.playlist.id == id; });
    }
    void star(const StarTargets&) override {}
    void unstar(const StarTargets&) override {}
    void setRating(const std::string&, int) override {}

private:
    struct Entry {
        Playlist playlist;
        std::vector<std::string> ids;
    };

    Entry& entry(const std::string& id) {
        for (Entry& e : lists_) {
            if (e.playlist.id == id) return e;
        }
        throw ApiError{"no such playlist"};
    }
    Playlist summary(const Entry& e) const {
        Playlist p = e.playlist;
        p.songCount = static_cast<int>(e.ids.size());
        p.durationSec = 0;
        for (const std::string& id : e.ids) p.durationSec += find(id).durationSec.value_or(0);
        return p;
    }
    Song find(const std::string& id) const { return songs_[static_cast<size_t>(std::stoi(id.substr(1)))]; }
    std::optional<std::string> cover(int i) const {
        if (covers_.isEmpty()) return std::nullopt;
        return covers_[i % covers_.size()].toStdString();
    }

    QStringList covers_;
    std::vector<Song> songs_;
    std::mutex mutex_;
    std::vector<Entry> lists_;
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
    for (const QFileInfo& file :
         QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"al-*.jpg"}, QDir::Files, QDir::Name)) {
        covers << file.absoluteFilePath();
    }

    DemoApi api(covers);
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
    auto size = [&] { shell.setSize(window.contentItem()->size()); };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);

    PageEnv env{.ui = shell.ui(),
                .player = player,
                .api = api,
                .library = library,
                .open = [&shell](Dest dest) { shell.open(dest); },
                .back = [&shell] { shell.back(); },
                .notice = [&shell](const QString& text) { shell.showNotice(text); },
                .shell = &shell};
    shell.setPageFactory(makePages(env));
    shell.setLibrary(&library);
    QObject::connect(&library, &LibraryData::notice, &shell, &AppShell::showNotice);

    const QString scene = value("--scene").isEmpty() ? QStringLiteral("playlist") : value("--scene");
    if (scene == "album") {
        shell.root(Dest{Dest::Kind::Home, {}});
        shell.open(Dest{Dest::Kind::Album, QStringLiteral("al3")});
    } else if (scene == "songs") {
        shell.root(Dest{Dest::Kind::Songs, {}});
    } else if (scene == "new") {
        shell.root(Dest{Dest::Kind::Playlists, {}});
    } else {
        shell.root(Dest{Dest::Kind::Playlists, {}});
        shell.open(Dest{Dest::Kind::Playlist, QStringLiteral("p1")});
    }
    // Something playing, with a rating, so the player bar's stars show.
    QTimer::singleShot(100, &shell, [&] { player.playQueue({api.getSong("s5")}, 0); });

    window.show();
    size();

    QTimer::singleShot(900, &shell, [&, scene] {
        auto* page = shell.findChild<PlaylistPage*>();
        if (scene == "new") {
            if (auto* lists = shell.findChild<PlaylistsPage*>()) {
                emit lists->newButton()->clicked();
            }
        } else if (scene == "rename" && page) {
            emit page->renameButton()->clicked();
        } else if (scene == "delete" && page) {
            emit page->deleteButton()->clicked();
        } else if (scene == "menu" && page) {
            QQuickItem* row = page->list()->itemAt(1);
            const QPointF at = row->mapToScene(QPointF(row->width() * 0.45, row->height() * 0.5));
            emit static_cast<ContextPressable*>(row)->contextRequested(at);
        } else if (scene == "add" && page) {
            // What "Add to playlist…" in a row's menu does.
            auto* row = static_cast<SongRow*>(page->list()->itemAt(1));
            menus::forSong(env, row->song(), row)[3].action();
        } else if (scene == "add-album") {
            menus::forAlbum(env, Album{.id = "al3", .name = "Album"}, &shell)[3].action();
        } else if (scene == "edited" && page) {
            page->move(0, 2);
            page->remove(1);
            page->rename(QStringLiteral("Road trip, edited"));
            library.addToPlaylist(page->playlist()->playlist, {"s3", "s4"});
        }
    });
    if (const QString capture = value("--capture"); !capture.isEmpty()) {
        QTimer::singleShot(2200, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
