// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "apollo/error.hpp"
#include "apollo/lyrics/lyrics.hpp"
#include "apollo/model/models.hpp"

namespace apollo {

struct UpdatePlaylist {
    std::optional<std::string> name;
    std::vector<std::string> add;
    std::vector<int> removeIndexes;
    std::optional<std::string> comment;
};

struct StarTargets {
    std::vector<std::string> songIds;
    std::vector<std::string> albumIds;
    std::vector<std::string> artistIds;
};

/// Implementations translate every failure (network, HTTP, Subsonic) into ApiError; nothing else may escape.
class SubsonicApi {
public:
    virtual ~SubsonicApi() = default;

    virtual void ping() = 0;
    virtual std::vector<Artist> getArtists() = 0;
    virtual ArtistWithAlbums getArtist(const std::string& id) = 0;
    virtual std::vector<Album> getAlbumList2(const std::string& type, int size, int offset) = 0;
    virtual AlbumWithSongs getAlbum(const std::string& id) = 0;
    virtual Song getSong(const std::string& id) = 0;
    virtual SearchResult search3(const std::string& query, int artistCount, int albumCount, int songCount) = 0;
    virtual std::vector<Song> getSimilarSongs(const std::string& id, int count) = 0;
    virtual std::vector<Song> getSimilarSongs2(const std::string& artistId, int count) = 0;
    virtual std::vector<Song> getRandomSongs(int size) = 0;
    virtual void scrobble(const std::string& id, bool submission, std::optional<std::int64_t> timeMs) = 0;
    virtual std::string streamUrl(const std::string& id) = 0;

    // Library management. Defaults throw so clients that don't need them stay unchanged.
    virtual std::vector<Playlist> getPlaylists() { unsupported(); }
    virtual PlaylistWithSongs getPlaylist(const std::string&) { unsupported(); }
    virtual void createPlaylist(const std::string&, const std::vector<std::string>&) { unsupported(); }
    /** Rewrites the playlist's songs in this order (used for reordering). */
    virtual void replacePlaylistSongs(const std::string&, const std::vector<std::string>&) { unsupported(); }
    virtual void updatePlaylist(const std::string&, const UpdatePlaylist&) { unsupported(); }
    virtual void deletePlaylist(const std::string&) { unsupported(); }
    virtual void star(const StarTargets&) { unsupported(); }
    virtual void unstar(const StarTargets&) { unsupported(); }
    /** 0 removes the rating, 1-5 sets it. */
    virtual void setRating(const std::string&, int) { unsupported(); }
    virtual Starred getStarred() { unsupported(); }
    virtual std::vector<Genre> getGenres() { unsupported(); }
    virtual std::vector<Song> getSongsByGenre(const std::string&, int, int) { unsupported(); }
    virtual std::vector<Album> getAlbumsByGenre(const std::string&, int, int) { unsupported(); }
    /** Songs matching query; an empty query lists the whole library page by page. */
    virtual std::vector<Song> searchSongs(const std::string&, int, int) { unsupported(); }
    /** Lyrics stored with the song on the server (embedded or .lrc); nullopt when there are none. */
    virtual std::optional<Lyrics> getLyrics(const std::string&) { unsupported(); }

    virtual std::string coverArtUrl(const std::string& id, std::optional<int> size) = 0;

private:
    [[noreturn]] static void unsupported() { throw ApiError{"Not available from this client"}; }
};

}  // namespace apollo
