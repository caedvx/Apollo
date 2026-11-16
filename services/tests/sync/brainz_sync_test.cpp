// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/sync/brainz_sync.hpp"
#include "fake_http_server.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace apollo::test;

namespace {

Album album(const std::string& id, std::optional<int> rating, std::optional<std::string> mbid) {
    return Album{.id = id, .name = id, .artist = "A", .artistId = "ar", .year = 2000, .songCount = 1,
                 .userRating = rating, .musicBrainzId = std::move(mbid)};
}

Song song(const std::string& id, std::optional<std::string> mbid) {
    return Song{.id = id, .title = id, .artist = "A", .artistId = "ar", .album = "B", .albumId = "al",
                .durationSec = 100, .track = 1, .discNumber = 1, .suffix = "flac", .samplingRate = 44100,
                .bitDepth = 16, .starred = true, .musicBrainzId = std::move(mbid)};
}

class LibraryApi : public SubsonicApi {
public:
    std::vector<Album> rated;
    std::vector<Song> starred;
    std::vector<int> offsets;

    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string& type, int size, int offset) override {
        offsets.push_back(offset);
        if (type != "highest") return {};
        std::vector<Album> page;
        for (int i = offset; i < offset + size && i < static_cast<int>(rated.size()); ++i) page.push_back(rated[i]);
        return page;
    }
    AlbumWithSongs getAlbum(const std::string&) override { throw ApiError{"unused"}; }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string&, std::optional<int>) override { return ""; }
    Starred getStarred() override { return Starred{.songs = starred}; }
};

}  // namespace

TEST_CASE("rates and loves only what has MusicBrainz ids", "[brainz_sync]") {
    std::vector<std::string> calls;
    BrainzSync sync([&](const std::string& id, int s) { calls.push_back("release:" + id + ":" + std::to_string(s)); },
                    [&](const std::string& id, int s) { calls.push_back("recording:" + id + ":" + std::to_string(s)); },
                    [&](const std::string& id, bool on) { calls.push_back("love:" + id + ":" + (on ? "true" : "false")); });
    sync.albumRated(album("a", 4, "rel"), 4);
    sync.albumRated(album("b", 4, std::nullopt), 4);
    sync.songRated(song("s", "rec"), 3);
    sync.songStarred(song("s", "rec"), false);
    sync.songStarred(song("t", std::nullopt), true);
    REQUIRE(calls == std::vector<std::string>{"release:rel:4", "recording:rec:3", "love:rec:false"});
}

TEST_CASE("syncAll pushes rated albums and favourite songs", "[brainz_sync]") {
    std::vector<std::string> calls;
    LibraryApi api;
    api.rated = {album("a", 5, "rel-a"), album("b", 3, std::nullopt), album("c", std::nullopt, "rel-c")};
    api.starred = {song("s", "rec-s"), song("t", std::nullopt)};
    BrainzSync sync([&](const std::string& id, int s) { calls.push_back("release:" + id + ":" + std::to_string(s)); },
                    nullptr,
                    [&](const std::string& id, bool on) { calls.push_back("love:" + id + ":" + (on ? "true" : "false")); });
    std::vector<std::string> progress;
    std::string summary = sync.syncAll(api, [&](const std::string& line) { progress.push_back(line); });
    REQUIRE(calls == std::vector<std::string>{"release:rel-a:5", "love:rec-s:true"});
    REQUIRE(summary == "Synced 1 album rating and 1 loved song. 2 had no MusicBrainz ID.");
    REQUIRE(progress == std::vector<std::string>{"Albums: 1", "Loves: 1"});
}

TEST_CASE("syncAll pages through a fully rated first page", "[brainz_sync]") {
    LibraryApi api;
    for (int i = 0; i < 501; ++i) api.rated.push_back(album(std::to_string(i), 4, "rel-" + std::to_string(i)));
    int rated = 0;
    BrainzSync sync([&](const std::string&, int) { ++rated; }, nullptr, nullptr);
    std::string summary = sync.syncAll(api, [](const std::string&) {});
    REQUIRE(api.offsets == std::vector<int>{0, 500});
    REQUIRE(rated == 501);
    REQUIRE(summary == "Synced 501 album ratings and 0 loved songs.");
}

TEST_CASE("makeBrainzSync follows the settings", "[brainz_sync]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{}; });
    Config config;
    REQUIRE(makeBrainzSync(config, std::nullopt, std::nullopt) == nullptr);
    REQUIRE(makeBrainzSync(config, "secret", std::nullopt) == nullptr);  // no MusicBrainz user

    config.musicBrainzUser = "yuru";
    config.listenBrainzOn = false;
    auto sync = makeBrainzSync(config, "secret", "tok", server.url() + "/ws/2", server.url() + "/1");
    REQUIRE(sync);
    sync->songStarred(song("s", "rec"), true);
    REQUIRE(server.requests().empty());
    sync->songRated(song("s", "rec"), 2);
    REQUIRE(server.requests().back().path == "/ws/2/rating");

    config.musicBrainzOn = false;
    config.listenBrainzOn = true;
    sync = makeBrainzSync(config, "secret", "tok", server.url() + "/ws/2", server.url() + "/1");
    REQUIRE(sync);
    std::size_t before = server.requests().size();
    sync->songRated(song("s", "rec"), 2);
    REQUIRE(server.requests().size() == before);
    sync->songStarred(song("s", "rec"), true);
    REQUIRE(server.requests().back().path == "/1/feedback/recording-feedback");
}
