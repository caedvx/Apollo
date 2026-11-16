// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include "apollo/services/lyrics/qt_lyrics_http.hpp"
#include "apollo/services/lyrics/word_lyrics_client.hpp"
#include "fake_http_server.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace apollo::test;

namespace {

Pairs auth() { return {{"u", "me"}, {"t", "tok"}, {"s", "salt"}}; }

FakeResponse json(std::string body, int status = 200) {
    return FakeResponse{.status = status, .body = std::move(body), .headers = {{"Content-Type", "application/json"}}};
}

}  // namespace

TEST_CASE("derive url for local and tailnet", "[lyrics][words]") {
    REQUIRE(deriveWordLyricsUrl("http://localhost:4533") == "http://localhost:4534");
    REQUIRE(deriveWordLyricsUrl("http://127.0.0.1:4533/") == "http://localhost:4534");
    REQUIRE(deriveWordLyricsUrl("https://apollo.tail1834fc.ts.net") == "https://apollo.tail1834fc.ts.net:8443");
}

TEST_CASE("client returns nullopt on 500", "[lyrics][words]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 500, .body = "boom"}; });
    REQUIRE_FALSE(WordLyricsClient(server.url(), auth).get("s1").has_value());
}

TEST_CASE("client returns nullopt on network error", "[lyrics][words]") {
    REQUIRE_FALSE(WordLyricsClient("http://127.0.0.1:1", auth).get("s1").has_value());
}

TEST_CASE("client returns nullopt on bad JSON", "[lyrics][words]") {
    FakeHttpServer server([](const FakeRequest&) { return json(R"({"record":null})"); });
    REQUIRE_FALSE(WordLyricsClient(server.url(), auth).get("s1").has_value());
}

TEST_CASE("decodes ready and sends auth", "[lyrics][words]") {
    FakeHttpServer server([](const FakeRequest&) {
        return json(
            R"({"status":"READY","record":{"songId":"s1","matchKey":"k","status":"READY","version":3,"language":"en","lyrics":{"synced":true,"lines":[{"startMs":1,"text":"hi","words":[{"startMs":1,"endMs":2,"text":"hi"}]}]}}})");
    });
    auto r = WordLyricsClient(server.url() + "/", auth).get("s1");
    REQUIRE(r);
    REQUIRE(r->status == "READY");
    REQUIRE(r->record->version == 3);
    REQUIRE(r->record->lyrics->hasWords());
    auto seen = server.requests();
    REQUIRE(seen.size() == 1);
    REQUIRE(seen[0].method == "GET");
    REQUIRE(seen[0].path == "/v1/words/s1");
    REQUIRE(seen[0].params == std::vector<std::pair<std::string, std::string>>{{"u", "me"}, {"t", "tok"}, {"s", "salt"}});
}

TEST_CASE("prioritise posts and swallows errors", "[lyrics][words]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 429}; });
    WordLyricsClient(server.url(), auth).prioritise("s1");
    auto seen = server.requests();
    REQUIRE(seen.size() == 1);
    REQUIRE(seen[0].method == "POST");
    REQUIRE(seen[0].path == "/v1/priority/s1");
    REQUIRE(seen[0].param("t") == "tok");
    REQUIRE_NOTHROW(WordLyricsClient("http://127.0.0.1:1", auth).prioritise("s1"));
}

TEST_CASE("ignores align version", "[lyrics][words]") {
    FakeHttpServer server([](const FakeRequest&) {
        return json(
            R"({"status":"READY","record":{"songId":"s1","status":"READY","version":3,"alignVersion":1,"meanScore":0.5,"lyrics":{"synced":true,"lines":[]}}})");
    });
    REQUIRE(WordLyricsClient(server.url(), auth).get("s1")->record->version == 3);
}

TEST_CASE("QtLyricsHttp passes query, headers, status and body through", "[lyrics][http]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 404, .body = "nope"}; });
    QtLyricsHttp http;
    auto res = http.get(server.url() + "/api/get", {{"track_name", "a+b & c"}}, {{"User-Agent", "Apollo"}});
    REQUIRE(res);
    REQUIRE(res->status == 404);
    REQUIRE(res->body == "nope");
    auto seen = server.requests();
    REQUIRE(seen[0].path == "/api/get");
    REQUIRE(seen[0].param("track_name") == "a+b & c");
    REQUIRE(seen[0].headers.at("user-agent") == "Apollo");
}

TEST_CASE("QtLyricsHttp lets only ApiError escape when unreachable", "[lyrics][http]") {
    QtLyricsHttp http;
    REQUIRE_THROWS_AS(http.get("http://127.0.0.1:1/api/get", {}, {}), ApiError);
}
