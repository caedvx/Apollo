// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>
#include <vector>

#include <QTemporaryDir>

#include "../../../core/tests/fake_subsonic_api.hpp"
#include "apollo/services/lyrics/lyrics_service.hpp"
#include "fake_http_server.hpp"
#include "lyrics_test_support.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace apollo::test;
namespace fs = std::filesystem;

// Only paths that never reach LRCLIB: synced server lyrics and stored entries.

TEST_CASE("server's synced lyrics are stored as a file and served from it", "[lyrics][service]") {
    QTemporaryDir tmp;
    const fs::path dir = pathOf(tmp) / "lyrics";
    FakeSubsonicApi api;
    api.lyrics["s1"] = wordLyrics("hello");
    LyricsService service(api, dir);

    REQUIRE_FALSE(service.cached("s1").has_value());
    REQUIRE(service.lyrics(song("s1")) == wordLyrics("hello"));
    REQUIRE(fs::exists(dir / "s1.json"));
    REQUIRE(service.cached("s1") == wordLyrics("hello"));

    api.lyrics.clear();
    api.calls.clear();
    REQUIRE(service.lyrics(song("s1")) == wordLyrics("hello"));
    REQUIRE(api.calls.empty());
}

TEST_CASE("a stored miss is not looked up again", "[lyrics][service]") {
    QTemporaryDir tmp;
    fs::copy_file(dataFile("not-found.json"), pathOf(tmp) / "s1.json");
    FakeSubsonicApi api;
    LyricsService service(api, pathOf(tmp));
    REQUIRE_FALSE(service.lyrics(song("s1")).has_value());
    REQUIRE(api.calls.empty());
}

TEST_CASE("upgrades does nothing without an aligner and forwards to one", "[lyrics][service]") {
    QTemporaryDir tmp;
    FakeSubsonicApi api;
    std::vector<Lyrics> got;
    auto collect = [&](const Lyrics& l) { got.push_back(l); };

    LyricsService plain(api, pathOf(tmp) / "lyrics");
    plain.upgrades(song("s1"), collect);
    REQUIRE(got.empty());

    FakeHttpServer aligner([](const FakeRequest& req) {
        if (req.method == "POST") return FakeResponse{.status = 202};
        return FakeResponse{
            .body = R"({"status":"READY","record":{"songId":"s1","status":"READY","version":1,"lyrics":{"synced":true,"lines":[{"startMs":0,"text":"hi","words":[{"startMs":0,"endMs":500,"text":"hi"}]}]}}})"};
    });
    auto words = std::make_unique<WordLyricsService>(WordLyricsClient(aligner.url(), {}), pathOf(tmp) / "word-lyrics");
    LyricsService withWords(api, pathOf(tmp) / "lyrics", std::move(words));
    withWords.upgrades(song("s1"), collect);
    REQUIRE(got == std::vector{wordLyrics("hi")});
    REQUIRE(fs::exists(pathOf(tmp) / "word-lyrics" / "s1.json"));
}
