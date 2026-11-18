// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QCoreApplication>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <any>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/artists/artist_grouping.hpp"
#include "apollo/services/exec/executor.hpp"

namespace apollo::services {
class BrainzSync;
}

namespace apollo::ui {

/// One tile per identity: aliases fold into their primary, album counts summed, starred if any member is, shown
/// under the merged name and sorted by it ignoring a leading "the " (Pages mergeAliases).
std::vector<Artist> mergeAliases(const std::vector<Artist>& artists, const ArtistAliases& aliases);

/// The library as the pages see it (port of the loaders in Pages, SongsPage, BrowsePages and
/// CollectionPages). Every request runs on the executor and answers on the UI thread through `done`, or `failed`
/// with a message; both are dropped if `context` has been destroyed by then (pass the page). Results are kept in
/// memory: asking again answers from memory, before the call returns, until invalidate(). Identical requests in
/// flight share one server round trip. Lives on the UI thread.
class LibraryData : public QObject {
    Q_OBJECT

public:
    template <class T>
    using Done = std::function<void(const T& value)>;
    using Failed = std::function<void(const QString& message)>;

    /// Albums and songs come in pages this big (Pages, SongsPage).
    static constexpr int PAGE = 500;

    /// `api` and `work` must outlive this. `retryDelay` is the first pause before a failed page is asked for again
    /// (SongsPage retrying: 3 tries, 800 ms then 1600 ms).
    LibraryData(SubsonicApi& api, services::Executor& work,
                std::chrono::milliseconds retryDelay = std::chrono::milliseconds{800}, QObject* parent = nullptr);
    ~LibraryData() override;

    /// Every album, in the Home shelf's default order (artists by their first year, each artist's albums oldest
    /// first: album_order::chronologicalByArtist with the alias names).
    void albums(QObject* context, Done<std::vector<Album>> done, Failed failed = {});
    /// Every album in the server's order for a getAlbumList2 `type` ("newest", "frequent", "starred", "highest",
    /// "alphabeticalByArtist" ...). "random" is a single page and never cached.
    void albumList(const QString& type, QObject* context, Done<std::vector<Album>> done, Failed failed = {});
    void album(const QString& id, QObject* context, Done<AlbumWithSongs> done, Failed failed = {});
    /// One entry per identity (mergeAliases), A to Z.
    void artists(QObject* context, Done<std::vector<Artist>> done, Failed failed = {});
    /// The artist and the albums of every alias, newest first, under the merged name (BrowsePages ArtistPage).
    void artist(const QString& id, QObject* context, Done<ArtistWithAlbums> done, Failed failed = {});
    /// Every song (searchSongs("") page by page, duplicates dropped); songsProgress() reports pages as they land.
    void songs(QObject* context, Done<std::vector<Song>> done, Failed failed = {});
    /// Every song of one genre (getSongsByGenre page by page, duplicates dropped), reported like songs().
    void genreSongs(const QString& genre, QObject* context, Done<std::vector<Song>> done, Failed failed = {});
    /// The server's genres, most songs first (SongsPage GenreChips). One try: a failure just means no chips.
    void genres(QObject* context, Done<std::vector<Genre>> done, Failed failed = {});
    /// search3 with BrowsePages's counts (12 artists, 20 albums, 40 songs), artists merged by alias. Not cached.
    void search(const QString& query, QObject* context, Done<SearchResult> done, Failed failed = {});
    void playlists(QObject* context, Done<std::vector<Playlist>> done, Failed failed = {});
    void playlist(const QString& id, QObject* context, Done<PlaylistWithSongs> done, Failed failed = {});
    void starred(QObject* context, Done<Starred> done, Failed failed = {});

    /// Forgets every cached result (or those whose key starts with `prefix`: "album:", "playlist" ...) and emits
    /// changed() so open pages can ask again.
    void invalidate(const QString& prefix = {});

    /// Which library artists are one identity. Changing it re-sorts albums and artists (emits changed()).
    void setAliases(ArtistAliases aliases);
    const ArtistAliases& aliases() const { return aliases_; }

    // Favourites (LibraryOps). Writes run one at a time in the order made; what was set this session wins over
    // the flag in a list loaded earlier, so a heart doesn't flip back when its row is rebuilt.
    bool isStarred(const std::string& id, bool loaded) const;
    void setStarred(const StarTargets& targets, bool on);

    // Ratings, 0 to 5 (LibraryOps ratingOf, rateSong, rateAlbum); 0 clears. Same rules as favourites.
    int ratingOf(const std::string& id, std::optional<int> loaded) const;
    void rateSong(const std::string& id, int rating);
    void rateAlbum(const std::string& id, int rating);

    // Playlist edits (LibraryOps), queued with the other writes so index-based edits land on the right rows.
    // Each forgets the cached playlists once the server has it, so open pages reload; a failure becomes a notice.
    void createPlaylist(const QString& name, std::vector<std::string> songIds);
    void addToPlaylist(const Playlist& playlist, std::vector<std::string> songIds);
    void removeFromPlaylist(const Playlist& playlist, int index);
    /// Rewrites the playlist's songs in this order.
    void reorderPlaylist(const Playlist& playlist, std::vector<std::string> songIds);
    void renamePlaylist(const Playlist& playlist, const QString& name);
    /// `then` runs on the UI thread once the server has deleted it, unless `context` has gone by then.
    void deletePlaylist(const Playlist& playlist, QObject* context = nullptr, std::function<void()> then = {});

    /// Where ratings and favourite songs are mirrored (MusicBrainz, ListenBrainz: ExternalSync). Asked at each
    /// write, as the settings may swap the sync; a null answer (or no source) mirrors nothing.
    using SyncSource = std::function<std::shared_ptr<services::BrainzSync>()>;
    void setExternalSync(SyncSource source) { sync_ = std::move(source); }

signals:
    /// Cached results were dropped or re-sorted; pages showing them should ask again.
    void changed();
    /// Songs loaded so far while songs() (empty `genre`) or genreSongs() pages through them.
    void songsProgress(int loaded, const QString& genre);
    /// A write failed or finished with something to say ("Added to Road trip"); the shell shows it as a notice.
    void notice(const QString& text);
    /// A heart or rating set this session changed for this id; rows showing it should read it again.
    void marksChanged(const QString& id);

private:
    struct Waiter {
        QPointer<QObject> context;
        std::function<void(const std::any&)> done;
        Failed failed;
    };

    /// The one path every request takes: answer from the cache, join a request in flight, or start `load` on the
    /// executor. `load` runs on a worker and must not touch `this`.
    template <class T>
    void request(const QString& key, bool cache, QObject* context, std::function<T()> load, Done<T> done, Failed failed);
    void finish(const QString& key, bool cache, std::any&& value, const QString& error);
    /// Runs `job` on the writes thread after the writes before it. On failure the notice reads "`failure`: reason"
    /// (just the reason when `failure` is empty; `fallback` when there is none); on success `then` runs here.
    void write(const QString& failure, std::function<void()> job, std::function<void()> then = {},
               const QString& fallback = QStringLiteral("server error"));
    /// Queues `push` after the write it follows; an outside service failing never undoes that write.
    void mirror(std::function<void(services::BrainzSync& sync, SubsonicApi& api)> push);
    /// The notice for a finished playlist write, then the reload.
    void playlistsChanged(const QString& message = {});

    SubsonicApi& api_;
    services::Executor& work_;
    std::chrono::milliseconds retryDelay_;
    ArtistAliases aliases_;
    QHash<QString, std::any> cache_;
    QHash<QString, std::vector<Waiter>> waiting_;
    /// Bumped by invalidate(): results of requests started before it are delivered but not cached.
    int generation_ = 0;
    QHash<QString, int> startedIn_;
    std::unordered_map<std::string, bool> starred_;
    std::unordered_map<std::string, int> ratings_;
    SyncSource sync_;
    /// Last, so it stops before the members its jobs use go away.
    services::Executor writes_{1};
};

template <class T>
void LibraryData::request(const QString& key, bool cache, QObject* context, std::function<T()> load, Done<T> done,
                          Failed failed) {
    auto deliver = [done = std::move(done)](const std::any& value) { done(std::any_cast<const T&>(value)); };
    if (auto hit = cache_.constFind(key); cache && hit != cache_.constEnd()) {
        deliver(*hit);
        return;
    }
    const bool started = waiting_.contains(key);
    waiting_[key].push_back(Waiter{QPointer<QObject>(context ? context : this), std::move(deliver), std::move(failed)});
    if (started) return;
    startedIn_[key] = generation_;
    // The job only holds a weak pointer to this; the answer is posted to the application object, which outlives
    // both, and dropped there if this has gone.
    work_.post([load = std::move(load), self = QPointer<LibraryData>(this), key, cache] {
        std::any value;
        QString error;
        try {
            value = load();
        } catch (const std::exception& e) {
            error = QString::fromUtf8(e.what());
            if (error.isEmpty()) error = QStringLiteral("Couldn't load");
        }
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, key, cache, value = std::move(value), error]() mutable {
                if (self) self->finish(key, cache, std::move(value), error);
            },
            Qt::QueuedConnection);
    });
}

}  // namespace apollo::ui
