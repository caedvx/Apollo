// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/library/library_data.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_set>

#include "apollo/error.hpp"
#include "apollo/library/album_order.hpp"
#include "apollo/services/exec/cancel.hpp"
#include "apollo/services/sync/brainz_sync.hpp"

namespace apollo::ui {

namespace {

std::string sortName(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return std::tolower(c); });
    if (name.starts_with("the ")) name.erase(0, 4);
    return name;
}

/// Calls `load` up to three times, pausing `delay` then twice that between tries (SongsPage retrying). Runs on a
/// worker; a stopped job gives up at once.
template <class F>
auto retrying(std::chrono::milliseconds delay, F load) {
    constexpr int TRIES = 3;
    for (int attempt = 1;; ++attempt) {
        try {
            return load();
        } catch (const ApiError&) {
            services::throwIfStopped();
            if (attempt == TRIES) throw;
            if (delay.count() > 0) services::cancellableSleep(delay * attempt);
        }
    }
}

/// Every album of a getAlbumList2 type, page after page until a short one.
std::vector<Album> allAlbums(SubsonicApi& api, const std::string& type, std::chrono::milliseconds retryDelay) {
    std::vector<Album> all;
    while (true) {
        const int offset = static_cast<int>(all.size());
        std::vector<Album> page = retrying(retryDelay, [&] { return api.getAlbumList2(type, LibraryData::PAGE, offset); });
        const bool last = page.size() < LibraryData::PAGE;
        all.insert(all.end(), std::make_move_iterator(page.begin()), std::make_move_iterator(page.end()));
        if (last) return all;
    }
}

}  // namespace

std::vector<Artist> mergeAliases(const std::vector<Artist>& artists, const ArtistAliases& aliases) {
    std::unordered_map<std::string, const Artist*> byId;
    for (const Artist& a : artists) byId[a.id] = &a;
    std::vector<Artist> merged;
    for (const Artist& a : artists) {
        if (aliases.primary(a.id) != a.id) continue;
        Artist one = a;
        one.name = aliases.name(a.id).value_or(a.name);
        int albums = 0;
        bool starred = false;
        for (const std::string& member : aliases.members(a.id)) {
            auto it = byId.find(member);
            if (it == byId.end()) continue;
            albums += it->second->albumCount.value_or(0);
            starred = starred || it->second->starred;
        }
        one.albumCount = albums;
        one.starred = starred;
        merged.push_back(std::move(one));
    }
    std::stable_sort(merged.begin(), merged.end(),
                     [](const Artist& a, const Artist& b) { return sortName(a.name) < sortName(b.name); });
    return merged;
}

LibraryData::LibraryData(SubsonicApi& api, services::Executor& work, std::chrono::milliseconds retryDelay, QObject* parent)
    : QObject(parent), api_(api), work_(work), retryDelay_(retryDelay) {}

LibraryData::~LibraryData() = default;

void LibraryData::albums(QObject* context, Done<std::vector<Album>> done, Failed failed) {
    request<std::vector<Album>>(
        QStringLiteral("albums"), true, context,
        [&api = api_, delay = retryDelay_, names = aliases_.names()] {
            return album_order::chronologicalByArtist(allAlbums(api, "alphabeticalByName", delay), names);
        },
        std::move(done), std::move(failed));
}

void LibraryData::albumList(const QString& type, QObject* context, Done<std::vector<Album>> done, Failed failed) {
    const bool random = type == QStringLiteral("random");
    request<std::vector<Album>>(
        QStringLiteral("albums:") + type, !random, context,
        [&api = api_, delay = retryDelay_, type = type.toStdString(), random] {
            if (random) return retrying(delay, [&] { return api.getAlbumList2(type, PAGE, 0); });
            return allAlbums(api, type, delay);
        },
        std::move(done), std::move(failed));
}

void LibraryData::album(const QString& id, QObject* context, Done<AlbumWithSongs> done, Failed failed) {
    request<AlbumWithSongs>(
        QStringLiteral("album:") + id, true, context,
        [&api = api_, delay = retryDelay_, id = id.toStdString()] { return retrying(delay, [&] { return api.getAlbum(id); }); },
        std::move(done), std::move(failed));
}

void LibraryData::artists(QObject* context, Done<std::vector<Artist>> done, Failed failed) {
    request<std::vector<Artist>>(
        QStringLiteral("artists"), true, context,
        [&api = api_, delay = retryDelay_, aliases = aliases_] {
            return mergeAliases(retrying(delay, [&] { return api.getArtists(); }), aliases);
        },
        std::move(done), std::move(failed));
}

void LibraryData::artist(const QString& id, QObject* context, Done<ArtistWithAlbums> done, Failed failed) {
    request<ArtistWithAlbums>(
        QStringLiteral("artist:") + id, true, context,
        [&api = api_, delay = retryDelay_, aliases = aliases_, id = id.toStdString()] {
            std::vector<ArtistWithAlbums> pages;
            for (const std::string& member : aliases.members(id)) {
                pages.push_back(retrying(delay, [&] { return api.getArtist(member); }));
            }
            const std::string primary = aliases.primary(id);
            auto main = std::find_if(pages.begin(), pages.end(), [&](const ArtistWithAlbums& p) { return p.artist.id == primary; });
            ArtistWithAlbums result;
            result.artist = (main != pages.end() ? *main : pages.front()).artist;
            result.artist.name = aliases.name(id).value_or(result.artist.name);
            std::unordered_set<std::string> seen;
            for (const ArtistWithAlbums& page : pages) {
                for (const Album& a : page.albums) {
                    if (seen.insert(a.id).second) result.albums.push_back(a);
                }
            }
            std::stable_sort(result.albums.begin(), result.albums.end(),
                             [](const Album& a, const Album& b) { return a.year.value_or(0) > b.year.value_or(0); });
            return result;
        },
        std::move(done), std::move(failed));
}

void LibraryData::songs(QObject* context, Done<std::vector<Song>> done, Failed failed) {
    genreSongs({}, context, std::move(done), std::move(failed));
}

void LibraryData::genreSongs(const QString& genre, QObject* context, Done<std::vector<Song>> done, Failed failed) {
    const QString key = genre.isEmpty() ? QStringLiteral("songs") : QStringLiteral("songs:") + genre;
    request<std::vector<Song>>(
        key, true, context,
        [&api = api_, delay = retryDelay_, self = QPointer<LibraryData>(this), genre] {
            const std::string name = genre.toStdString();
            std::vector<Song> all;
            std::unordered_set<std::string> seen;
            int offset = 0;
            while (true) {
                std::vector<Song> page = retrying(delay, [&] {
                    return name.empty() ? api.searchSongs("", PAGE, offset) : api.getSongsByGenre(name, PAGE, offset);
                });
                offset += static_cast<int>(page.size());
                for (Song& song : page) {
                    if (seen.insert(song.id).second) all.push_back(std::move(song));
                }
                const int loaded = static_cast<int>(all.size());
                QMetaObject::invokeMethod(
                    QCoreApplication::instance(),
                    [self, loaded, genre] { if (self) emit self->songsProgress(loaded, genre); }, Qt::QueuedConnection);
                if (static_cast<int>(page.size()) < PAGE) return all;
            }
        },
        std::move(done), std::move(failed));
}

void LibraryData::genres(QObject* context, Done<std::vector<Genre>> done, Failed failed) {
    request<std::vector<Genre>>(
        QStringLiteral("genres"), true, context, [&api = api_] { return api.getGenres(); }, std::move(done),
        std::move(failed));
}

void LibraryData::search(const QString& query, QObject* context, Done<SearchResult> done, Failed failed) {
    request<SearchResult>(
        QStringLiteral("search:") + query, false, context,
        [&api = api_, aliases = aliases_, query = query.toStdString()] {
            SearchResult result = api.search3(query, 12, 20, 40);
            std::vector<Artist> artists;
            std::unordered_set<std::string> seen;
            for (Artist a : result.artists) {
                a.name = aliases.name(a.id).value_or(a.name);
                a.id = aliases.primary(a.id);
                if (seen.insert(a.id).second) artists.push_back(std::move(a));
            }
            result.artists = std::move(artists);
            return result;
        },
        std::move(done), std::move(failed));
}

void LibraryData::playlists(QObject* context, Done<std::vector<Playlist>> done, Failed failed) {
    request<std::vector<Playlist>>(
        QStringLiteral("playlists"), true, context,
        [&api = api_, delay = retryDelay_] { return retrying(delay, [&] { return api.getPlaylists(); }); },
        std::move(done), std::move(failed));
}

void LibraryData::playlist(const QString& id, QObject* context, Done<PlaylistWithSongs> done, Failed failed) {
    request<PlaylistWithSongs>(
        QStringLiteral("playlist:") + id, true, context,
        [&api = api_, delay = retryDelay_, id = id.toStdString()] { return retrying(delay, [&] { return api.getPlaylist(id); }); },
        std::move(done), std::move(failed));
}

void LibraryData::starred(QObject* context, Done<Starred> done, Failed failed) {
    request<Starred>(
        QStringLiteral("starred"), true, context,
        [&api = api_, delay = retryDelay_] { return retrying(delay, [&] { return api.getStarred(); }); },
        std::move(done), std::move(failed));
}

void LibraryData::finish(const QString& key, bool cache, std::any&& value, const QString& error) {
    std::vector<Waiter> waiters = waiting_.take(key);
    const bool current = startedIn_.take(key) == generation_;
    if (error.isEmpty() && cache && current) cache_.insert(key, value);
    for (Waiter& waiter : waiters) {
        if (!waiter.context) continue;
        if (error.isEmpty()) waiter.done(value);
        else if (waiter.failed) waiter.failed(error);
    }
}

void LibraryData::invalidate(const QString& prefix) {
    for (auto it = cache_.begin(); it != cache_.end();) {
        if (it.key().startsWith(prefix)) it = cache_.erase(it);
        else ++it;
    }
    // Answers already on their way were loaded before this: deliver them, but don't keep them.
    ++generation_;
    emit changed();
}

void LibraryData::setAliases(ArtistAliases aliases) {
    aliases_ = std::move(aliases);
    // Album order and artist names both come from the aliases.
    for (auto it = cache_.begin(); it != cache_.end();) {
        if (it.key() == QStringLiteral("albums") || it.key().startsWith(QStringLiteral("artist"))) it = cache_.erase(it);
        else ++it;
    }
    ++generation_;
    emit changed();
}

bool LibraryData::isStarred(const std::string& id, bool loaded) const {
    auto it = starred_.find(id);
    return it == starred_.end() ? loaded : it->second;
}

void LibraryData::setStarred(const StarTargets& targets, bool on) {
    for (const auto* ids : {&targets.songIds, &targets.albumIds, &targets.artistIds}) {
        for (const std::string& id : *ids) {
            starred_[id] = on;
            emit marksChanged(QString::fromStdString(id));
        }
    }
    cache_.remove(QStringLiteral("starred"));
    write(QStringLiteral("Couldn't update favourite"), [&api = api_, targets, on] {
        if (on) api.star(targets);
        else api.unstar(targets);
    });
    // Only songs are loved on ListenBrainz (LibraryOps starSong).
    for (const std::string& id : targets.songIds) {
        mirror([id, on](services::BrainzSync& sync, SubsonicApi& api) { sync.songStarred(api.getSong(id), on); });
    }
}

int LibraryData::ratingOf(const std::string& id, std::optional<int> loaded) const {
    auto it = ratings_.find(id);
    return it == ratings_.end() ? loaded.value_or(0) : it->second;
}

void LibraryData::rateSong(const std::string& id, int rating) {
    ratings_[id] = rating;
    emit marksChanged(QString::fromStdString(id));
    write(QStringLiteral("Couldn't save rating"), [&api = api_, id, rating] { api.setRating(id, rating); });
    mirror([id, rating](services::BrainzSync& sync, SubsonicApi& api) { sync.songRated(api.getSong(id), rating); });
}

void LibraryData::rateAlbum(const std::string& id, int rating) {
    ratings_[id] = rating;
    emit marksChanged(QString::fromStdString(id));
    write(QStringLiteral("Couldn't save rating"), [&api = api_, id, rating] { api.setRating(id, rating); });
    mirror([id, rating](services::BrainzSync& sync, SubsonicApi& api) { sync.albumRated(api.getAlbum(id).album, rating); });
}

void LibraryData::createPlaylist(const QString& name, std::vector<std::string> songIds) {
    write(QStringLiteral("Couldn't create ") + name,
          [&api = api_, name = name.toStdString(), songIds = std::move(songIds)] { api.createPlaylist(name, songIds); },
          [this, name] { playlistsChanged(QStringLiteral("Created ") + name); });
}

void LibraryData::addToPlaylist(const Playlist& playlist, std::vector<std::string> songIds) {
    const QString name = QString::fromStdString(playlist.name);
    const QString done = songIds.size() == 1 ? QStringLiteral("Added to ") + name
                                             : QStringLiteral("Added %1 songs to %2").arg(songIds.size()).arg(name);
    write(QStringLiteral("Couldn't add to ") + name,
          [&api = api_, id = playlist.id, songIds = std::move(songIds)] { api.updatePlaylist(id, UpdatePlaylist{.add = songIds}); },
          [this, done] { playlistsChanged(done); });
}

void LibraryData::removeFromPlaylist(const Playlist& playlist, int index) {
    write(QStringLiteral("Couldn't remove from ") + QString::fromStdString(playlist.name),
          [&api = api_, id = playlist.id, index] { api.updatePlaylist(id, UpdatePlaylist{.removeIndexes = {index}}); },
          [this] { playlistsChanged(); });
}

void LibraryData::reorderPlaylist(const Playlist& playlist, std::vector<std::string> songIds) {
    write(QStringLiteral("Couldn't reorder ") + QString::fromStdString(playlist.name),
          [&api = api_, id = playlist.id, songIds = std::move(songIds)] { api.replacePlaylistSongs(id, songIds); },
          [this] { playlistsChanged(); });
}

void LibraryData::renamePlaylist(const Playlist& playlist, const QString& name) {
    write(QStringLiteral("Couldn't rename"),
          [&api = api_, id = playlist.id, name = name.toStdString()] { api.updatePlaylist(id, UpdatePlaylist{.name = name}); },
          [this] { playlistsChanged(); });
}

void LibraryData::deletePlaylist(const Playlist& playlist, QObject* context, std::function<void()> then) {
    const QString name = QString::fromStdString(playlist.name);
    const bool hasContext = context != nullptr;
    write(QStringLiteral("Couldn't delete ") + name, [&api = api_, id = playlist.id] { api.deletePlaylist(id); },
          [this, name, hasContext, context = QPointer<QObject>(context), then = std::move(then)] {
              playlistsChanged(QStringLiteral("Deleted ") + name);
              if (then && (!hasContext || context)) then();
          });
}

void LibraryData::playlistsChanged(const QString& message) {
    if (!message.isEmpty()) emit notice(message);
    invalidate(QStringLiteral("playlist"));
}

void LibraryData::write(const QString& failure, std::function<void()> job, std::function<void()> then,
                        const QString& fallback) {
    writes_.post([job = std::move(job), then = std::move(then), failure, fallback, self = QPointer<LibraryData>(this)] {
        std::optional<QString> error;
        try {
            job();
        } catch (const std::exception& e) {
            QString reason = QString::fromUtf8(e.what());
            if (reason.isEmpty()) reason = fallback;
            error = failure.isEmpty() ? reason : failure + QStringLiteral(": ") + reason;
        }
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, error, then] {
                if (!self) return;
                if (error) emit self->notice(*error);
                else if (then) then();
            },
            Qt::QueuedConnection);
    });
}

void LibraryData::mirror(std::function<void(services::BrainzSync& sync, SubsonicApi& api)> push) {
    std::shared_ptr<services::BrainzSync> sync = sync_ ? sync_() : nullptr;
    if (!sync) return;
    write({}, [&api = api_, sync, push = std::move(push)] { push(*sync, api); }, {}, QStringLiteral("Couldn't sync"));
}

}  // namespace apollo::ui
