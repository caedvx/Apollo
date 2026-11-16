// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <QByteArray>
#include <QCryptographicHash>
#include <QUrl>
#include <QUrlQuery>

#include "apollo/error.hpp"
#include "apollo/services/subsonic/subsonic_client.hpp"
#include "fake_http_server.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace apollo::test;

namespace {

std::string fixture(const std::string& name) {
    std::ifstream in(std::string(APOLLO_TEST_DATA_DIR) + "/" + name + ".json");
    REQUIRE(in);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

std::string md5(const std::string& s) {
    return QCryptographicHash::hash(QByteArray::fromStdString(s), QCryptographicHash::Md5).toHex().toStdString();
}

/// A fake Navidrome answering every request with one fixture, plus a client pointed at it.
struct Api {
    explicit Api(const std::string& name, const std::string& password = "pw")
        : server([body = fixture(name)](const FakeRequest&) {
              return FakeResponse{.status = 200, .body = body, .headers = {{"Content-Type", "application/json"}}};
          }),
          client(server.url(), "Yuru", password) {}

    FakeHttpServer server;
    SubsonicClient client;
};

std::vector<std::string> all(const FakeRequest& request, const std::string& name) {
    std::vector<std::string> out;
    for (const auto& [key, value] : request.params) {
        if (key == name) out.push_back(value);
    }
    return out;
}

/// Path and first value of each query parameter of a URL string.
struct ParsedUrl {
    std::string path;
    QUrlQuery query;
    std::string param(const char* name) const {
        return query.queryItemValue(name, QUrl::FullyDecoded).toStdString();
    }
    bool has(const char* name) const { return query.hasQueryItem(name); }
};

ParsedUrl parse(const std::string& url) {
    QUrl u(QString::fromStdString(url));
    return {u.path().toStdString(), QUrlQuery(u)};
}

}  // namespace

TEST_CASE("auth params: token and salt present", "[subsonic]") {
    Api api("getAlbum");
    api.client.getAlbum("al1");
    auto requests = api.server.requests();
    REQUIRE(requests.size() == 1);
    const FakeRequest& u = requests[0];
    REQUIRE(u.path == "/rest/getAlbum");
    REQUIRE(u.param("u") == "Yuru");
    REQUIRE(u.param("v") == "1.16.1");
    REQUIRE(u.param("c") == "Apollo");
    REQUIRE(u.param("f") == "json");
    std::string salt = u.param("s");
    REQUIRE(salt.size() >= 6);
    REQUIRE(u.param("t") == md5("pw" + salt));
    REQUIRE(u.param("id") == "al1");
}

TEST_CASE("parses getAlbum", "[subsonic]") {
    Api api("getAlbum");
    AlbumWithSongs a = api.client.getAlbum("al1");
    REQUIRE(a.album.name == "Abbey Road");
    REQUIRE(a.album.year == 1969);
    REQUIRE(a.songs.size() == 2);
    REQUIRE(a.songs[0].id == "s1");
    REQUIRE(a.songs[1].id == "s2");
    const Song& s = a.songs[0];
    REQUIRE(s.samplingRate == 96000);
    REQUIRE(s.bitDepth == 24);
    REQUIRE(s.durationSec == 259);
    REQUIRE(s.artistId == "ar1");
    REQUIRE(s.coverArt == "al-al1");
}

TEST_CASE("parses search3", "[subsonic]") {
    Api api("search3");
    SearchResult r = api.client.search3("beat", 5, 5, 20);
    REQUIRE(r.artists.size() == 1);
    REQUIRE(r.albums.size() == 1);
    REQUIRE(r.albums[0].name == "Abbey Road");
    REQUIRE(r.songs.size() == 1);
    REQUIRE(r.songs[0].id == "s1");
    REQUIRE(api.server.requests().at(0).param("query") == "beat");
}

TEST_CASE("parses getSimilarSongs2", "[subsonic]") {
    Api api("getSimilarSongs2");
    auto songs = api.client.getSimilarSongs2("ar1", 30);
    REQUIRE(songs.size() == 2);
    REQUIRE(songs[0].id == "s1");
    REQUIRE(songs[1].id == "s2");
    Api empty("getSimilarSongs2-empty");
    REQUIRE(empty.client.getSimilarSongs2("ar1", 30).empty());
}

TEST_CASE("parses getArtists across indexes", "[subsonic]") {
    Api api("getArtists");
    auto artists = api.client.getArtists();
    REQUIRE(artists.size() == 2);
    REQUIRE(artists[0].name == "The Beatles");
    REQUIRE(artists[1].name == "Cody ChesnuTT");
}

TEST_CASE("Subsonic error throws with the server's code and message", "[subsonic]") {
    Api api("error40");
    try {
        api.client.ping();
        FAIL("ping should throw");
    } catch (const SubsonicError& e) {
        REQUIRE(e.code == 40);
        REQUIRE(std::string(e.what()) == "Wrong username or password");
    }
}

TEST_CASE("stream URL is raw", "[subsonic]") {
    Api api("getAlbum");
    ParsedUrl u = parse(api.client.streamUrl("s1"));
    REQUIRE(u.path == "/rest/stream");
    REQUIRE(u.param("format") == "raw");
    REQUIRE(u.param("id") == "s1");
    REQUIRE(u.has("t"));
}

TEST_CASE("cover art URL is stable for caching", "[subsonic]") {
    Api api("getAlbum");
    REQUIRE(api.client.coverArtUrl("al-1", 600) == api.client.coverArtUrl("al-1", 600));
    // Stream URLs keep a fresh salt.
    REQUIRE(api.client.streamUrl("s1") != api.client.streamUrl("s1"));
}

TEST_CASE("parses playlists", "[subsonic]") {
    Api lists("getPlaylists");
    auto playlists = lists.client.getPlaylists();
    REQUIRE_FALSE(playlists.empty());
    REQUIRE(playlists.front().name == "Classic Rock Drive");
    REQUIRE(playlists.front().songCount == 38);
    Api one("getPlaylist");
    PlaylistWithSongs p = one.client.getPlaylist("2lbJ02aaABuYW5WBEqAC4J");
    REQUIRE(p.playlist.name == "Classic Rock Drive");
    REQUIRE(p.songs.size() == 3);
}

TEST_CASE("parses starred and genres", "[subsonic]") {
    Api starredApi("getStarred2");
    Starred starred = starredApi.client.getStarred();
    REQUIRE_FALSE(starred.songs.empty());
    REQUIRE(std::ranges::all_of(starred.songs, &Song::starred));
    Api genresApi("getGenres");
    auto genres = genresApi.client.getGenres();
    REQUIRE_FALSE(genres.empty());
    REQUIRE(genres.front().name == "Rock");
    REQUIRE(genres.front().songCount == 724);
}

TEST_CASE("write calls send the right params", "[subsonic]") {
    Api api("getAlbum");
    api.client.star({.songIds = {"s1"}, .albumIds = {"al1"}, .artistIds = {}});
    api.client.setRating("s1", 4);
    api.client.createPlaylist("Late", {"s1", "s2"});
    api.client.replacePlaylistSongs("p1", {"s2", "s1"});
    api.client.updatePlaylist("p1", {.name = "Later", .add = {"s3"}, .removeIndexes = {0}, .comment = std::nullopt});
    auto q = api.server.requests();
    REQUIRE(q.size() == 5);
    REQUIRE(all(q[0], "id") == std::vector<std::string>{"s1"});
    REQUIRE(all(q[0], "albumId") == std::vector<std::string>{"al1"});
    REQUIRE(q[1].param("rating") == "4");
    REQUIRE(all(q[2], "songId") == std::vector<std::string>{"s1", "s2"});
    REQUIRE(q[3].param("playlistId") == "p1");
    REQUIRE(all(q[3], "songId") == std::vector<std::string>{"s2", "s1"});
    REQUIRE(q[4].param("name") == "Later");
    REQUIRE(all(q[4], "songIdToAdd") == std::vector<std::string>{"s3"});
    REQUIRE(all(q[4], "songIndexToRemove") == std::vector<std::string>{"0"});
}

TEST_CASE("parses Navidrome lyrics", "[subsonic]") {
    Api api("getLyricsBySongId");
    std::optional<Lyrics> l = api.client.getLyrics("q1");
    REQUIRE(l);
    REQUIRE(l->synced);
    REQUIRE(l->lines[1].startMs == 30'430);
    REQUIRE(l->lines[1].text == "Love of my life, you've hurt me");
    Api none("getLyricsBySongId-none");
    REQUIRE(none.client.getLyrics("b1") == std::nullopt);
}

TEST_CASE("updatePlaylist with a comment is sent as a form POST", "[subsonic]") {
    FakeHttpServer server([](const FakeRequest&) {
        return FakeResponse{.status = 200, .body = R"({"subsonic-response":{"status":"ok","version":"1.16.1"}})"};
    });
    std::string big(50'000, 'x');
    SubsonicClient(server.url(), "Yuru", "pw").updatePlaylist("p1", {.name = {}, .add = {}, .removeIndexes = {}, .comment = big});
    auto requests = server.requests();
    REQUIRE(requests.size() == 1);
    REQUIRE(requests[0].method == "POST");
    REQUIRE(requests[0].body.find("comment=" + big) != std::string::npos);
}

TEST_CASE("HTTP errors and broken JSON become ApiError", "[subsonic]") {
    FakeHttpServer server([](const FakeRequest& r) {
        if (r.path == "/rest/ping") return FakeResponse{.status = 500, .body = "boom"};
        return FakeResponse{.status = 200, .body = "not json"};
    });
    SubsonicClient client(server.url(), "Yuru", "pw");
    try {
        client.ping();
        FAIL("ping should throw");
    } catch (const SubsonicError& e) {
        REQUIRE(e.code == 500);
        REQUIRE(std::string(e.what()) == "HTTP 500 from ping");
    }
    REQUIRE_THROWS_AS(client.getArtists(), ApiError);
}

TEST_CASE("injected salt drives the token", "[subsonic]") {
    Api api("getAlbum");
    // SaltSource must be thread-safe, so the counter is atomic.
    std::atomic<int> n = 0;
    SubsonicClient client(api.server.url(), "Yuru", "pw", [&] { return "salt" + std::to_string(n++); });
    // Salts 0 and 1 go to the image and aligner salts in the constructor.
    auto auth = client.authParams();
    REQUIRE(std::ranges::find(auth, std::pair<std::string, std::string>{"s", "salt1"}) != auth.end());
    REQUIRE(std::ranges::find(auth, std::pair<std::string, std::string>{"t", md5("pwsalt1")}) != auth.end());
    client.ping();
    REQUIRE(api.server.requests().at(0).param("s") == "salt2");
    REQUIRE(parse(client.coverArtUrl("c1", std::nullopt)).param("s") == "salt0");
    REQUIRE_FALSE(parse(client.coverArtUrl("c1", std::nullopt)).has("size"));
}

TEST_CASE("model mapping: starred presence, blank musicBrainzId, zero rating", "[subsonic]") {
    FakeHttpServer server([](const FakeRequest&) {
        return FakeResponse{.status = 200, .body = R"({"subsonic-response":{"status":"ok","song":{
            "id":"s9","starred":"2026-01-01T00:00:00Z","musicBrainzId":"  ","userRating":0,"extra":true}}})"};
    });
    Song s = SubsonicClient(server.url(), "Yuru", "pw").getSong("s9");
    REQUIRE(s.id == "s9");
    REQUIRE(s.title.empty());
    REQUIRE(s.starred);
    REQUIRE(s.musicBrainzId == std::nullopt);
    REQUIRE(s.userRating == std::nullopt);
}

TEST_CASE("numbers out of int range become ApiError, whole floats are accepted", "[subsonic]") {
    // The requested id is the duration the fake server answers with.
    FakeHttpServer server([](const FakeRequest& r) {
        return FakeResponse{.status = 200,
                            .body = R"({"subsonic-response":{"status":"ok","song":{"id":"s1","duration":)" +
                                    r.param("id") + "}}}"};
    });
    SubsonicClient client(server.url(), "Yuru", "pw");
    REQUIRE_THROWS_AS(client.getSong("1e300"), ApiError);
    REQUIRE_THROWS_AS(client.getSong("3000000000"), ApiError);
    REQUIRE_THROWS_AS(client.getSong("180.5"), ApiError);
    REQUIRE(client.getSong("180.0").durationSec == 180);
}
