// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/artists/artist_aliases_json.hpp"
#include "apollo/services/artists/artist_identity.hpp"
#include "fake_http_server.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace apollo::test;
using namespace std::chrono_literals;

namespace {

std::string fixture(const std::string& name) {
    std::ifstream in(std::filesystem::path(APOLLO_TEST_DATA_DIR) / (name + ".json"), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

class ArtistsApi : public SubsonicApi {
public:
    std::vector<Artist> artists = {Artist{.id = "k", .name = "Kanye West", .albumCount = 9},
                                   Artist{.id = "y", .name = "Ye", .albumCount = 1},
                                   Artist{.id = "d", .name = "MF Doom", .albumCount = 1, .musicBrainzId = "doom"}};
    bool failing = false;

    void ping() override {}
    std::vector<Artist> getArtists() override {
        if (failing) throw ApiError{"offline"};
        return artists;
    }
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
    std::string coverArtUrl(const std::string&, std::optional<int>) override { return ""; }
};

FakeResponse musicBrainz(const FakeRequest& r) {
    std::string q = r.param("query");
    return {.body = fixture(q.find("Kanye") != std::string::npos ? "Kanye_West" : "Ye"),
            .headers = {{"Content-Type", "application/json"}}};
}

}  // namespace

TEST_CASE("merges Ye and Kanye, and caches lookups", "[artist_identity]") {
    QTemporaryDir dir;
    auto cache = std::filesystem::path(dir.path().toStdString()) / "mb" / "artists.json";
    FakeHttpServer server(musicBrainz);
    ArtistsApi api;

    ArtistIdentity identity(api, cache, 0ms, server.url() + "/ws/2/artist/");
    int changes = 0;
    identity.setOnChanged([&](const ArtistAliases&) { ++changes; });
    identity.refresh();
    ArtistAliases aliases = identity.aliases();
    REQUIRE(aliases.members("y") == std::vector<std::string>{"k", "y"});
    REQUIRE(aliases.name("y") == "Kanye West");
    REQUIRE(changes == 2);
    auto asked = server.requests();
    INFO("MF Doom has a tagged MBID and needs no lookup");
    REQUIRE(asked.size() == 2);
    for (const auto& r : asked) {
        REQUIRE(r.path == "/ws/2/artist/");
        REQUIRE(r.param("query").find("alias:") != std::string::npos);
        REQUIRE(r.param("fmt") == "json");
        REQUIRE(r.param("limit") == "5");
        REQUIRE(r.headers.at("user-agent") == "Apollo/1.0 ( https://github.com/caedvx )");
    }
    REQUIRE(asked[0].param("query") == R"(artist:"Kanye West" OR alias:"Kanye West")");

    auto written = artistCacheFromJson(read(cache));
    REQUIRE(written);
    REQUIRE(written->size() == 2);
    REQUIRE((*written)[0].first == "Kanye West");
    REQUIRE_FALSE(std::filesystem::exists(cache.string() + ".tmp"));

    ArtistIdentity again(api, cache, 0ms, server.url() + "/ws/2/artist/");
    again.refresh();
    INFO("second run reads the cache");
    REQUIRE(server.requests().size() == 2);
    REQUIRE(again.aliases().members("k") == std::vector<std::string>{"k", "y"});
}

TEST_CASE("a failed lookup is not cached and is retried next time", "[artist_identity]") {
    QTemporaryDir dir;
    auto cache = std::filesystem::path(dir.path().toStdString()) / "artists.json";
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 503}; });
    ArtistsApi api;
    ArtistIdentity identity(api, cache, 0ms, server.url() + "/ws/2/artist/");
    identity.refresh();
    REQUIRE(server.requests().size() == 2);
    REQUIRE_FALSE(std::filesystem::exists(cache));
    REQUIRE(identity.aliases().members("y") == std::vector<std::string>{"y"});

    server.setHandler(musicBrainz);
    identity.refresh();
    REQUIRE(server.requests().size() == 4);
    REQUIRE(identity.aliases().members("y") == std::vector<std::string>{"k", "y"});
}

TEST_CASE("an unreachable library leaves the aliases alone", "[artist_identity]") {
    QTemporaryDir dir;
    FakeHttpServer server(musicBrainz);
    ArtistsApi api;
    api.failing = true;
    ArtistIdentity identity(api, std::filesystem::path(dir.path().toStdString()) / "artists.json", 0ms,
                            server.url() + "/ws/2/artist/");
    int changes = 0;
    identity.setOnChanged([&](const ArtistAliases&) { ++changes; });
    identity.refresh();
    REQUIRE(changes == 0);
    REQUIRE(server.requests().empty());
    REQUIRE(identity.aliases().members("y") == std::vector<std::string>{"y"});
}

TEST_CASE("a corrupt cache is treated as empty and rewritten", "[artist_identity]") {
    QTemporaryDir dir;
    auto cache = std::filesystem::path(dir.path().toStdString()) / "artists.json";
    std::ofstream(cache) << "not json";
    FakeHttpServer server(musicBrainz);
    ArtistsApi api;
    ArtistIdentity identity(api, cache, 0ms, server.url() + "/ws/2/artist/");
    identity.refresh();
    REQUIRE(server.requests().size() == 2);
    REQUIRE(artistCacheFromJson(read(cache)));
}

TEST_CASE("lookups are spaced apart", "[artist_identity]") {
    QTemporaryDir dir;
    FakeHttpServer server(musicBrainz);
    ArtistsApi api;
    ArtistIdentity identity(api, std::filesystem::path(dir.path().toStdString()) / "artists.json", 300ms,
                            server.url() + "/ws/2/artist/");
    auto start = std::chrono::steady_clock::now();
    identity.refresh();
    REQUIRE(std::chrono::steady_clock::now() - start >= 300ms);
}
