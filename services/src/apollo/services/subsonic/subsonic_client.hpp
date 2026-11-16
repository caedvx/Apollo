// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/error.hpp"
#include "apollo/services/net/http.hpp"

namespace apollo::services {

/// A Subsonic `status: failed` answer or an HTTP error status, with the server's code and message.
struct SubsonicError : ApiError {
    SubsonicError(int code, const std::string& message) : ApiError(message), code(code) {}
    int code;
};

/// Subsonic/OpenSubsonic over HttpClient, with token auth (t = md5(password + salt)). Blocking: call it from an
/// Executor worker, never from the UI thread.
class SubsonicClient : public SubsonicApi {
public:
    /// Returns a fresh random salt each call; tests inject a predictable one. Must be thread-safe: every request
    /// draws a salt, and requests run on several Executor workers at once.
    using SaltSource = std::function<std::string()>;

    SubsonicClient(std::string serverUrl, std::string user, std::string password, SaltSource salt = {},
                   std::string clientName = "Apollo");

    /// Subsonic credentials for sibling services (the word-timing aligner); one salt for this instance.
    Pairs authParams() const;

    void ping() override;
    std::vector<Artist> getArtists() override;
    ArtistWithAlbums getArtist(const std::string& id) override;
    std::vector<Album> getAlbumList2(const std::string& type, int size, int offset) override;
    AlbumWithSongs getAlbum(const std::string& id) override;
    Song getSong(const std::string& id) override;
    SearchResult search3(const std::string& query, int artistCount, int albumCount, int songCount) override;
    std::vector<Song> getSimilarSongs(const std::string& id, int count) override;
    std::vector<Song> getSimilarSongs2(const std::string& artistId, int count) override;
    std::vector<Song> getRandomSongs(int size) override;
    void scrobble(const std::string& id, bool submission, std::optional<std::int64_t> timeMs) override;
    std::string streamUrl(const std::string& id) override;

    std::vector<Playlist> getPlaylists() override;
    PlaylistWithSongs getPlaylist(const std::string& id) override;
    void createPlaylist(const std::string& name, const std::vector<std::string>& songIds) override;
    void replacePlaylistSongs(const std::string& playlistId, const std::vector<std::string>& songIds) override;
    void updatePlaylist(const std::string& id, const UpdatePlaylist& update) override;
    void deletePlaylist(const std::string& id) override;
    void star(const StarTargets& targets) override;
    void unstar(const StarTargets& targets) override;
    void setRating(const std::string& id, int rating) override;
    Starred getStarred() override;
    std::vector<Genre> getGenres() override;
    std::vector<Song> getSongsByGenre(const std::string& genre, int count, int offset) override;
    std::vector<Album> getAlbumsByGenre(const std::string& genre, int size, int offset) override;
    std::vector<Song> searchSongs(const std::string& query, int count, int offset) override;
    std::optional<Lyrics> getLyrics(const std::string& songId) override;

    std::string coverArtUrl(const std::string& id, std::optional<int> size) override;

private:
    Pairs authFor(const std::string& salt) const;
    std::string endpoint(const std::string& method) const;
    std::string url(const std::string& method, const Pairs& params, const std::string& salt) const;
    /// GET with every parameter in the query string; returns the checked "subsonic-response" object.
    nlohmann::json call(const std::string& method, const Pairs& params = {});
    /// Long values (a playlist comment) go in a form body, which OpenSubsonic servers accept for every method.
    nlohmann::json post(const std::string& method, const Pairs& form);

    std::string baseUrl_;
    std::string user_;
    std::string password_;
    SaltSource salt_;
    std::string clientName_;
    /// One salt per session for image URLs, so the same cover keeps the same URL and caches.
    std::string imageSalt_;
    std::string authSalt_;
    HttpClient http_;
};

}  // namespace apollo::services
