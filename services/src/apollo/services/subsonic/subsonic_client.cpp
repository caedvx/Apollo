// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/subsonic/subsonic_client.hpp"

#include <algorithm>
#include <functional>
#include <utility>

#include <QByteArray>
#include <QCryptographicHash>
#include <QRandomGenerator>

#include <nlohmann/json.hpp>

#include "apollo/services/subsonic/subsonic_dto.hpp"
#include "apollo/text.hpp"

namespace apollo::services {

using Json = nlohmann::json;
namespace dto = subsonic_dto;

namespace {

constexpr const char* kVersion = "1.16.1";

std::string hex(const QByteArray& bytes) { return bytes.toHex().toStdString(); }

std::string md5Hex(const std::string& text) {
    QByteArray data(text.data(), static_cast<qsizetype>(text.size()));
    return hex(QCryptographicHash::hash(data, QCryptographicHash::Md5));
}

/// 8 random bytes as 16 hex digits.
std::string randomSalt() {
    QByteArray bytes(8, '\0');
    for (char& b : bytes) b = static_cast<char>(QRandomGenerator::system()->bounded(256));
    return hex(bytes);
}

/// The object under key, or null when absent; dto::list on null gives an empty list.
const Json& child(const Json& j, const char* key) {
    static const Json none;
    auto it = j.find(key);
    return it == j.end() ? none : *it;
}

void append(Pairs& params, const std::string& key, const std::vector<std::string>& values) {
    for (const auto& v : values) params.emplace_back(key, v);
}

void append(Pairs& params, const std::string& key, const std::optional<std::string>& value) {
    if (value) params.emplace_back(key, *value);
}

std::string trimEnd(std::string s, char c) {
    while (!s.empty() && s.back() == c) s.pop_back();
    return s;
}

/// Runs a parse step, turning malformed JSON into ApiError so nothing else escapes the client.
template <typename Parse>
auto parsed(const std::string& method, Parse parse) {
    try {
        return parse();
    } catch (const Json::exception& e) {
        throw ApiError{"Bad response from " + method + ": " + e.what()};
    }
}

}  // namespace

SubsonicClient::SubsonicClient(std::string serverUrl, std::string user, std::string password, SaltSource salt,
                               std::string clientName)
    : baseUrl_(trimEnd(std::move(serverUrl), '/')),
      user_(std::move(user)),
      password_(std::move(password)),
      salt_(salt ? std::move(salt) : SaltSource(randomSalt)),
      clientName_(std::move(clientName)),
      imageSalt_(salt_()),
      authSalt_(salt_()) {}

Pairs SubsonicClient::authFor(const std::string& salt) const {
    return {{"u", user_}, {"t", md5Hex(password_ + salt)}, {"s", salt},
            {"v", kVersion}, {"c", clientName_}, {"f", "json"}};
}

Pairs SubsonicClient::authParams() const { return authFor(authSalt_); }

std::string SubsonicClient::endpoint(const std::string& method) const { return baseUrl_ + "/rest/" + method; }

std::string SubsonicClient::url(const std::string& method, const Pairs& params, const std::string& salt) const {
    Pairs all = authFor(salt);
    all.insert(all.end(), params.begin(), params.end());
    return endpoint(method) + "?" + HttpClient::encodeQuery(all);
}

namespace {

Json decode(const std::string& method, const HttpReply& reply) {
    if (reply.status < 200 || reply.status > 299) {
        throw SubsonicError(reply.status, "HTTP " + std::to_string(reply.status) + " from " + method);
    }
    Json body = Json::parse(reply.body, nullptr, false);
    if (!body.is_object() || !body.contains("subsonic-response") || !body["subsonic-response"].is_object()) {
        throw ApiError{"Bad response from " + method};
    }
    Json response = std::move(body["subsonic-response"]);
    if (response.value("status", std::string{}) != "ok") {
        const Json& error = child(response, "error");
        if (!error.is_object()) throw SubsonicError(-1, "Subsonic call " + method + " failed");
        const Json& rawCode = child(error, "code");
        int code = rawCode.is_null() ? -1 : dto::toInt(rawCode);
        std::string message = error.value("message", std::string{});
        throw SubsonicError(code, message);
    }
    return response;
}

}  // namespace

Json SubsonicClient::call(const std::string& method, const Pairs& params) {
    Pairs query = authFor(salt_());
    query.insert(query.end(), params.begin(), params.end());
    HttpReply reply = http_.get(endpoint(method), query);
    return parsed(method, [&] { return decode(method, reply); });
}

Json SubsonicClient::post(const std::string& method, const Pairs& form) {
    HttpRequest request{
        .method = "POST",
        .url = endpoint(method),
        .query = authFor(salt_()),
        .headers = {{"Content-Type", "application/x-www-form-urlencoded"}},
        .body = HttpClient::encodeQuery(form),
    };
    HttpReply reply = http_.send(request);
    return parsed(method, [&] { return decode(method, reply); });
}

void SubsonicClient::ping() { call("ping"); }

std::vector<Artist> SubsonicClient::getArtists() {
    Json r = call("getArtists");
    return parsed("getArtists", [&] {
        std::vector<Artist> out;
        for (const Json& index : dto::list(child(r, "artists"), "index")) {
            for (Artist& a : dto::artists(index, "artist")) out.push_back(std::move(a));
        }
        return out;
    });
}

ArtistWithAlbums SubsonicClient::getArtist(const std::string& id) {
    Json r = call("getArtist", {{"id", id}});
    const Json& a = child(r, "artist");
    if (!a.is_object()) throw SubsonicError(70, "Artist " + id + " not found");
    return parsed("getArtist", [&] { return ArtistWithAlbums{dto::artist(a), dto::albums(a, "album")}; });
}

std::vector<Album> SubsonicClient::getAlbumList2(const std::string& type, int size, int offset) {
    Json r = call("getAlbumList2", {{"type", type}, {"size", std::to_string(size)}, {"offset", std::to_string(offset)}});
    return parsed("getAlbumList2", [&] { return dto::albums(child(r, "albumList2"), "album"); });
}

AlbumWithSongs SubsonicClient::getAlbum(const std::string& id) {
    Json r = call("getAlbum", {{"id", id}});
    const Json& a = child(r, "album");
    if (!a.is_object()) throw SubsonicError(70, "Album " + id + " not found");
    return parsed("getAlbum", [&] { return AlbumWithSongs{dto::album(a), dto::songs(a, "song")}; });
}

Song SubsonicClient::getSong(const std::string& id) {
    Json r = call("getSong", {{"id", id}});
    const Json& s = child(r, "song");
    if (!s.is_object()) throw SubsonicError(70, "Song " + id + " not found");
    return parsed("getSong", [&] { return dto::song(s); });
}

SearchResult SubsonicClient::search3(const std::string& query, int artistCount, int albumCount, int songCount) {
    Json r = call("search3", {{"query", query},
                              {"artistCount", std::to_string(artistCount)},
                              {"albumCount", std::to_string(albumCount)},
                              {"songCount", std::to_string(songCount)}});
    return parsed("search3", [&] {
        const Json& s = child(r, "searchResult3");
        return SearchResult{dto::artists(s, "artist"), dto::albums(s, "album"), dto::songs(s, "song")};
    });
}

std::vector<Song> SubsonicClient::getSimilarSongs(const std::string& id, int count) {
    Json r = call("getSimilarSongs", {{"id", id}, {"count", std::to_string(count)}});
    return parsed("getSimilarSongs", [&] { return dto::songs(child(r, "similarSongs"), "song"); });
}

std::vector<Song> SubsonicClient::getSimilarSongs2(const std::string& artistId, int count) {
    Json r = call("getSimilarSongs2", {{"id", artistId}, {"count", std::to_string(count)}});
    return parsed("getSimilarSongs2", [&] { return dto::songs(child(r, "similarSongs2"), "song"); });
}

std::vector<Song> SubsonicClient::getRandomSongs(int size) {
    Json r = call("getRandomSongs", {{"size", std::to_string(size)}});
    return parsed("getRandomSongs", [&] { return dto::songs(child(r, "randomSongs"), "song"); });
}

void SubsonicClient::scrobble(const std::string& id, bool submission, std::optional<std::int64_t> timeMs) {
    Pairs params{{"id", id}, {"submission", submission ? "true" : "false"}};
    if (timeMs) params.emplace_back("time", std::to_string(*timeMs));
    call("scrobble", params);
}

std::vector<Playlist> SubsonicClient::getPlaylists() {
    Json r = call("getPlaylists");
    return parsed("getPlaylists", [&] {
        std::vector<Playlist> out;
        for (const Json& p : dto::list(child(r, "playlists"), "playlist")) out.push_back(dto::playlist(p));
        return out;
    });
}

PlaylistWithSongs SubsonicClient::getPlaylist(const std::string& id) {
    Json r = call("getPlaylist", {{"id", id}});
    const Json& p = child(r, "playlist");
    if (!p.is_object()) throw SubsonicError(70, "Playlist " + id + " not found");
    return parsed("getPlaylist", [&] { return PlaylistWithSongs{dto::playlist(p), dto::songs(p, "entry")}; });
}

void SubsonicClient::createPlaylist(const std::string& name, const std::vector<std::string>& songIds) {
    Pairs params{{"name", name}};
    append(params, "songId", songIds);
    call("createPlaylist", params);
}

void SubsonicClient::replacePlaylistSongs(const std::string& playlistId, const std::vector<std::string>& songIds) {
    Pairs params{{"playlistId", playlistId}};
    append(params, "songId", songIds);
    call("createPlaylist", params);
}

void SubsonicClient::updatePlaylist(const std::string& id, const UpdatePlaylist& update) {
    Pairs params{{"playlistId", id}};
    append(params, "name", update.name);
    append(params, "comment", update.comment);
    append(params, "songIdToAdd", update.add);
    for (int index : update.removeIndexes) params.emplace_back("songIndexToRemove", std::to_string(index));
    if (update.comment) {
        post("updatePlaylist", params);
        return;
    }
    call("updatePlaylist", params);
}

void SubsonicClient::deletePlaylist(const std::string& id) { call("deletePlaylist", {{"id", id}}); }

namespace {

Pairs starParams(const StarTargets& targets) {
    Pairs params;
    append(params, "id", targets.songIds);
    append(params, "albumId", targets.albumIds);
    append(params, "artistId", targets.artistIds);
    return params;
}

}  // namespace

void SubsonicClient::star(const StarTargets& targets) { call("star", starParams(targets)); }

void SubsonicClient::unstar(const StarTargets& targets) { call("unstar", starParams(targets)); }

void SubsonicClient::setRating(const std::string& id, int rating) {
    call("setRating", {{"id", id}, {"rating", std::to_string(std::clamp(rating, 0, 5))}});
}

Starred SubsonicClient::getStarred() {
    Json r = call("getStarred2");
    return parsed("getStarred2", [&] {
        const Json& s = child(r, "starred2");
        return Starred{dto::artists(s, "artist"), dto::albums(s, "album"), dto::songs(s, "song")};
    });
}

std::vector<Genre> SubsonicClient::getGenres() {
    Json r = call("getGenres");
    auto genres = parsed("getGenres", [&] {
        std::vector<Genre> out;
        for (const Json& g : dto::list(child(r, "genres"), "genre")) out.push_back(dto::genre(g));
        return out;
    });
    std::ranges::stable_sort(genres, std::greater{}, &Genre::songCount);
    return genres;
}

std::vector<Song> SubsonicClient::getSongsByGenre(const std::string& genre, int count, int offset) {
    Json r = call("getSongsByGenre",
                  {{"genre", genre}, {"count", std::to_string(count)}, {"offset", std::to_string(offset)}});
    return parsed("getSongsByGenre", [&] { return dto::songs(child(r, "songsByGenre"), "song"); });
}

std::vector<Album> SubsonicClient::getAlbumsByGenre(const std::string& genre, int size, int offset) {
    Json r = call("getAlbumList2", {{"type", "byGenre"},
                                    {"genre", genre},
                                    {"size", std::to_string(size)},
                                    {"offset", std::to_string(offset)}});
    return parsed("getAlbumList2", [&] { return dto::albums(child(r, "albumList2"), "album"); });
}

std::vector<Song> SubsonicClient::searchSongs(const std::string& query, int count, int offset) {
    Json r = call("search3", {{"query", query},
                              {"artistCount", "0"},
                              {"albumCount", "0"},
                              {"songCount", std::to_string(count)},
                              {"songOffset", std::to_string(offset)}});
    return parsed("search3", [&] { return dto::songs(child(r, "searchResult3"), "song"); });
}

std::optional<Lyrics> SubsonicClient::getLyrics(const std::string& songId) {
    Json r = call("getLyricsBySongId", {{"id", songId}});
    return parsed("getLyricsBySongId", [&]() -> std::optional<Lyrics> {
        std::vector<Json> all = dto::list(child(r, "lyricsList"), "structuredLyrics");
        auto isSynced = [](const Json& l) { return l.value("synced", false); };
        auto hasLines = [](const Json& l) { return !dto::list(l, "line").empty(); };
        // Synced lyrics first, then any with lines.
        auto best = std::ranges::find_if(all, [&](const Json& l) { return isSynced(l) && hasLines(l); });
        if (best == all.end()) best = std::ranges::find_if(all, hasLines);
        if (best == all.end()) return std::nullopt;

        Lyrics lyrics{.synced = isSynced(*best), .lines = {}};
        for (const Json& line : dto::list(*best, "line")) {
            std::optional<std::int64_t> start;
            if (lyrics.synced && line.contains("start") && !line["start"].is_null()) {
                start = dto::toInt64(line["start"]);
            }
            std::string text{ascii::trim(line.value("value", std::string{}))};
            lyrics.lines.push_back(LyricLine{.startMs = start, .text = std::move(text), .words = std::nullopt});
        }
        return lyrics;
    });
}

std::string SubsonicClient::streamUrl(const std::string& id) {
    return url("stream", {{"id", id}, {"format", "raw"}}, salt_());
}

std::string SubsonicClient::coverArtUrl(const std::string& id, std::optional<int> size) {
    Pairs params{{"id", id}};
    if (size) params.emplace_back("size", std::to_string(*size));
    return url("getCoverArt", params, imageSalt_);
}

}  // namespace apollo::services
