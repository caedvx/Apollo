// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <thread>
#include <vector>

#include <QTemporaryDir>
#include <nlohmann/json.hpp>

#include "apollo/error.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/services/lyrics/word_lyrics_service.hpp"
#include "fake_http_server.hpp"
#include "lyrics_test_support.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace apollo::test;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

std::string ready(const std::string& id, std::int64_t version, const std::string& text) {
    nlohmann::json record = {{"songId", id}, {"status", "READY"}, {"version", version}, {"lyrics", wordLyrics(text)}};
    return nlohmann::json{{"status", "READY"}, {"record", record}}.dump();
}

const std::string queued = R"({"status":"QUEUED","record":null})";

// The aligner: counts GETs and POSTs; `respond` gets the 1-based GET number.
struct Aligner {
    std::atomic<int> gets = 0;
    std::atomic<int> posts = 0;
    std::function<FakeResponse(int)> respond;
    FakeHttpServer server{[this](const FakeRequest& req) {
        if (req.method == "POST") {
            ++posts;
            return FakeResponse{.status = 202};
        }
        return respond(++gets);
    }};

    explicit Aligner(std::function<FakeResponse(int)> r) : respond(std::move(r)) {}
    WordLyricsClient client() { return WordLyricsClient(server.url(), {}); }
};

FakeResponse ok(std::string body) { return FakeResponse{.status = 200, .body = std::move(body)}; }

// Records the delays instead of waiting, like the the old app tests' virtual time.
struct FakeClock {
    std::vector<std::chrono::milliseconds> slept;
    WordLyricsService::Sleep sleep() {
        return [this](std::chrono::milliseconds d) { slept.push_back(d); };
    }
};

std::vector<Lyrics> collect(WordLyricsService& service, const std::string& id) {
    std::vector<Lyrics> got;
    service.upgrades(song(id), [&](const Lyrics& l) { got.push_back(l); });
    return got;
}

WordLyricsService service(Aligner& aligner, const fs::path& dir, FakeClock& clock) {
    return WordLyricsService(aligner.client(), dir, 5'000ms, 180'000ms, clock.sleep());
}

}  // namespace

TEST_CASE("ready is cached and served offline", "[lyrics][words]") {
    QTemporaryDir tmp;
    FakeClock clock;
    Aligner online([](int) { return ok(ready("s1", 1, "hello")); });
    auto first = service(online, pathOf(tmp), clock);
    REQUIRE(collect(first, "s1") == std::vector{wordLyrics("hello")});

    Aligner down([](int) { return FakeResponse{.status = 500}; });
    auto offline = service(down, pathOf(tmp), clock);
    REQUIRE(offline.cached("s1") == wordLyrics("hello"));
    REQUIRE(collect(offline, "s1") == std::vector{wordLyrics("hello")});
    REQUIRE_FALSE(offline.cached("other").has_value());
}

TEST_CASE("pending then ready emits once", "[lyrics][words]") {
    QTemporaryDir tmp;
    FakeClock clock;
    Aligner aligner([](int n) { return ok(n < 3 ? queued : ready("s1", 1, "yo")); });
    auto svc = service(aligner, pathOf(tmp), clock);
    REQUIRE(collect(svc, "s1") == std::vector{wordLyrics("yo")});
    REQUIRE(aligner.posts == 1);
    REQUIRE(aligner.gets == 3);
    REQUIRE(clock.slept == std::vector<std::chrono::milliseconds>{5'000ms, 5'000ms});
}

TEST_CASE("gives up after three minutes", "[lyrics][words]") {
    QTemporaryDir tmp;
    FakeClock clock;
    Aligner aligner([](int) { return ok(queued); });
    auto svc = service(aligner, pathOf(tmp), clock);
    REQUIRE(collect(svc, "s1").empty());
    // Polls at 0, 5 s, ... 180 s, as the old app's `waited <= giveUpMs` loop.
    REQUIRE(aligner.gets == 37);
}

TEST_CASE("rejected stops at once", "[lyrics][words]") {
    QTemporaryDir tmp;
    FakeClock clock;
    for (const char* status : {"REJECTED", "NO_LYRICS", "UNSUPPORTED_LANGUAGE"}) {
        Aligner aligner([status](int) { return ok(std::string(R"({"status":")") + status + R"(","record":null})"); });
        auto svc = service(aligner, pathOf(tmp), clock);
        REQUIRE(collect(svc, "s1").empty());
        REQUIRE(aligner.gets == 1);
    }
    REQUIRE(clock.slept.empty());
}

TEST_CASE("newer version replaces copy", "[lyrics][words]") {
    QTemporaryDir tmp;
    FakeClock clock;
    Aligner v1([](int) { return ok(ready("s1", 1, "old")); });
    auto first = service(v1, pathOf(tmp), clock);
    collect(first, "s1");
    Aligner v2([](int) { return ok(ready("s1", 2, "new")); });
    auto svc = service(v2, pathOf(tmp), clock);
    REQUIRE(collect(svc, "s1") == std::vector{wordLyrics("old"), wordLyrics("new")});
    REQUIRE(svc.cached("s1") == wordLyrics("new"));
}

TEST_CASE("same version emits copy only", "[lyrics][words]") {
    QTemporaryDir tmp;
    FakeClock clock;
    Aligner v1([](int) { return ok(ready("s1", 1, "old")); });
    auto first = service(v1, pathOf(tmp), clock);
    collect(first, "s1");
    Aligner again([](int) { return ok(ready("s1", 1, "old")); });
    auto svc = service(again, pathOf(tmp), clock);
    REQUIRE(collect(svc, "s1") == std::vector{wordLyrics("old")});
}

TEST_CASE("newer non-ready record drops copy", "[lyrics][words]") {
    QTemporaryDir tmp;
    FakeClock clock;
    Aligner v1([](int) { return ok(ready("s1", 1, "old")); });
    auto first = service(v1, pathOf(tmp), clock);
    collect(first, "s1");
    Aligner rejected([](int) { return ok(R"({"status":"REJECTED","record":{"songId":"s1","status":"REJECTED","version":2}})"); });
    auto svc = service(rejected, pathOf(tmp), clock);
    REQUIRE(collect(svc, "s1") == std::vector{wordLyrics("old")});
    REQUIRE_FALSE(fs::exists(pathOf(tmp) / "s1.json"));
    REQUIRE_FALSE(svc.cached("s1").has_value());
    REQUIRE(collect(svc, "s1").empty());
}

TEST_CASE("reads the old app's offline copy", "[lyrics][words]") {
    QTemporaryDir tmp;
    fs::copy_file(dataFile("word-copy.json"), pathOf(tmp) / "w1.json");
    FakeClock clock;
    Aligner down([](int) { return FakeResponse{.status = 500}; });
    auto svc = service(down, pathOf(tmp), clock);
    auto copy = svc.cached("w1");
    REQUIRE(copy);
    REQUIRE(copy->hasWords());
    REQUIRE(copy->lines[0].words->at(0) == Word{19700, 20880, "Whenever"});
    REQUIRE(copy->lines[1].words->empty());
}

TEST_CASE("odd song ids get the old app's safe file names", "[lyrics][words]") {
    QTemporaryDir tmp;
    FakeClock clock;
    Aligner aligner([](int) { return ok(ready("a/b é😀", 1, "x")); });
    auto svc = service(aligner, pathOf(tmp), clock);
    collect(svc, "a/b é😀");
    REQUIRE(fs::exists(pathOf(tmp) / "a_b____.json"));
    REQUIRE(svc.cached("a/b é😀") == wordLyrics("x"));
}

TEST_CASE("cancelled job stops polling", "[lyrics][words]") {
    QTemporaryDir tmp;
    Aligner aligner([](int) { return ok(queued); });
    WordLyricsService svc(aligner.client(), pathOf(tmp), 20ms, 180'000ms);
    Executor executor;
    std::stop_source song;
    std::atomic<bool> cancelled = false;
    executor.post(
        [&] {
            try {
                svc.upgrades(apollo::test::song("s1"), [](const Lyrics&) {});
            } catch (const ApiError&) {
                cancelled = true;
            }
        },
        song.get_token());

    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (aligner.gets < 2 && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(5ms);
    REQUIRE(aligner.gets >= 2);
    song.request_stop();
    executor.drain();
    REQUIRE(cancelled);
    std::this_thread::sleep_for(100ms);
    const int seen = aligner.gets;
    std::this_thread::sleep_for(300ms);
    REQUIRE(aligner.gets == seen);
}
