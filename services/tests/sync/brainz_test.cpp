// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <regex>
#include <string>

#include "apollo/error.hpp"
#include "apollo/services/sync/brainz.hpp"
#include "fake_http_server.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace apollo::test;
using namespace std::chrono_literals;

namespace {

bool contains(const std::string& haystack, const std::string& needle) { return haystack.find(needle) != std::string::npos; }

std::string field(const std::string& header, const std::string& name) {
    std::smatch m;
    std::regex re(name + R"re(="?([^",]*)"?)re");
    return std::regex_search(header, m, re) ? m[1].str() : "";
}

FakeResponse digestServer(const FakeRequest& r) {
    if (r.path.ends_with("/release/rel-1")) {
        return {.body = R"({"id":"rel-1","release-group":{"id":"rg-9"}})", .headers = {{"Content-Type", "application/json"}}};
    }
    if (!r.headers.contains("authorization")) {
        return {.status = 401,
                .headers = {{"WWW-Authenticate", R"(Digest realm="musicbrainz.org", nonce="abc", qop="auth", algorithm=MD5)"}}};
    }
    return {.body = "<metadata/>"};
}

}  // namespace

TEST_CASE("MusicBrainz rates the release group with digest login", "[brainz]") {
    FakeHttpServer server(digestServer);
    MusicBrainz mb("yuru", "secret", 0ms, server.url() + "/ws/2");
    mb.rateRelease("rel-1", 4);
    auto seen = server.requests();
    REQUIRE(seen.front().param("inc") == "release-groups");
    REQUIRE(seen.front().param("fmt") == "json");
    const FakeRequest& post = seen.back();
    REQUIRE(post.method == "POST");
    REQUIRE(post.path == "/ws/2/rating");
    REQUIRE(post.param("client") == "the old package-1.0");
    INFO(post.body);
    REQUIRE(contains(post.body, R"(<release-group id="rg-9"><user-rating>80</user-rating></release-group>)"));
    REQUIRE(post.headers.at("content-type") == "application/xml; charset=utf-8");
    const std::string& auth = post.headers.at("authorization");
    INFO(auth);
    REQUIRE(auth.starts_with("Digest "));
    REQUIRE(contains(auth, "username=\"yuru\""));
    REQUIRE(contains(auth, "nonce=\"abc\""));
    REQUIRE(contains(auth, "qop=auth"));
    REQUIRE(post.headers.at("user-agent").starts_with("ApolloDesktop/"));

    std::string uri = field(auth, "uri");
    REQUIRE(uri == "/ws/2/rating?client=the old package-1.0");
    std::string cnonce = field(auth, "cnonce");
    REQUIRE(cnonce.size() == 16);
    REQUIRE(field(auth, "response") ==
            digestResponse("yuru", "secret", "musicbrainz.org", "POST", uri, "abc", "00000001", cnonce, "auth"));
}

TEST_CASE("MusicBrainz recording rating and clearing", "[brainz]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.body = "<metadata/>"}; });
    MusicBrainz mb("yuru", "secret", 0ms, server.url() + "/ws/2");
    mb.rateRecording("rec-1", 0);
    std::string body = server.requests().back().body;
    INFO(body);
    REQUIRE(contains(body, R"(<recording id="rec-1"><user-rating>0</user-rating></recording>)"));
    REQUIRE(body.starts_with(R"(<metadata xmlns="http://musicbrainz.org/ns/mmd-2.0#">)"));
}

TEST_CASE("MusicBrainz passes opaque back and uses the legacy digest without qop", "[brainz]") {
    FakeHttpServer server([](const FakeRequest& r) {
        if (r.headers.contains("authorization")) return FakeResponse{};
        return FakeResponse{.status = 401, .headers = {{"WWW-Authenticate", R"(Digest realm="r", nonce="n", opaque="op")"}}};
    });
    MusicBrainz mb("yuru", "secret", 0ms, server.url() + "/ws/2");
    mb.rateRecording("rec-1", 5);
    std::string auth = server.requests().back().headers.at("authorization");
    INFO(auth);
    REQUIRE(contains(auth, R"(opaque="op")"));
    REQUIRE_FALSE(contains(auth, "qop="));
    REQUIRE(field(auth, "response") ==
            digestResponse("yuru", "secret", "r", "POST", "/ws/2/rating?client=the old package-1.0", "n", "", "", std::nullopt));
}

TEST_CASE("MusicBrainz failures carry the the old app messages", "[brainz]") {
    SECTION("wrong password") {
        FakeHttpServer server([](const FakeRequest& r) {
            if (r.headers.contains("authorization")) return FakeResponse{.status = 401};
            return FakeResponse{.status = 401, .headers = {{"WWW-Authenticate", R"(Digest realm="r", nonce="n")"}}};
        });
        MusicBrainz mb("yuru", "bad", 0ms, server.url() + "/ws/2");
        REQUIRE_THROWS_WITH(mb.rateRecording("rec-1", 3), "MusicBrainz username or password is wrong");
    }
    SECTION("no challenge") {
        FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 401}; });
        MusicBrainz mb("yuru", "bad", 0ms, server.url() + "/ws/2");
        REQUIRE_THROWS_WITH(mb.rateRecording("rec-1", 3), "MusicBrainz refused the login");
    }
    SECTION("unknown release") {
        FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 404}; });
        MusicBrainz mb("yuru", "secret", 0ms, server.url() + "/ws/2");
        REQUIRE_THROWS_WITH(mb.rateRelease("nope", 3), "MusicBrainz couldn't find that release (404)");
    }
    SECTION("release without a group") {
        FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.body = R"({"id":"rel-1"})"}; });
        MusicBrainz mb("yuru", "secret", 0ms, server.url() + "/ws/2");
        REQUIRE_THROWS_WITH(mb.rateRelease("rel-1", 3), "MusicBrainz has no release group for that release");
    }
    SECTION("server error") {
        FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 503}; });
        MusicBrainz mb("yuru", "secret", 0ms, server.url() + "/ws/2");
        REQUIRE_THROWS_WITH(mb.rateRecording("rec-1", 3), "MusicBrainz rating failed (503)");
    }
}

TEST_CASE("MusicBrainz spaces its requests", "[brainz]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{}; });
    MusicBrainz mb("yuru", "secret", 300ms, server.url() + "/ws/2");
    auto start = std::chrono::steady_clock::now();
    mb.rateRecording("a", 1);
    mb.rateRecording("b", 2);
    mb.rateRecording("c", 3);
    REQUIRE(std::chrono::steady_clock::now() - start >= 600ms);
}

TEST_CASE("ListenBrainz loves and unloves with the token", "[brainz]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.body = R"({"status":"ok"})"}; });
    ListenBrainz lb("tok", server.url() + "/1");
    lb.love("rec-1", true);
    lb.love("rec-1", false);
    auto seen = server.requests();
    REQUIRE(seen[0].path == "/1/feedback/recording-feedback");
    REQUIRE(seen[0].headers.at("authorization") == "Token tok");
    REQUIRE(seen[0].headers.at("content-type") == "application/json");
    REQUIRE(seen[0].body == R"({"recording_mbid":"rec-1","score":1})");
    REQUIRE(seen[1].body == R"({"recording_mbid":"rec-1","score":0})");
}

TEST_CASE("ListenBrainz love failures carry the the old app messages", "[brainz]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 401}; });
    ListenBrainz lb("tok", server.url() + "/1");
    REQUIRE_THROWS_WITH(lb.love("rec-1", true), "ListenBrainz token is wrong");
    server.setHandler([](const FakeRequest&) { return FakeResponse{.status = 500}; });
    REQUIRE_THROWS_WITH(lb.love("rec-1", true), "ListenBrainz love failed (500)");
}

TEST_CASE("digestResponse matches the RFC example", "[brainz]") {
    // RFC 2617 §3.5: Mufasa / "Circle Of Life" against testrealm@host.com.
    auto r = digestResponse("Mufasa", "Circle Of Life", "testrealm@host.com", "GET", "/dir/index.html",
                            "dcd98b7102dd2f0e8b11d0f600bfb0c093", "00000001", "0a4f113b", "auth");
    REQUIRE(r == "6629fae49393a05397450978507c4ef1");
}

TEST_CASE("ListenBrainz validates the token", "[brainz]") {
    FakeHttpServer server([](const FakeRequest& r) {
        if (r.headers.contains("authorization") && r.headers.at("authorization") == "Token good") {
            return FakeResponse{.body = R"({"valid":true,"user_name":"yuru"})"};
        }
        return FakeResponse{.body = R"({"valid":false})"};
    });
    REQUIRE(ListenBrainz("good", server.url() + "/1").validate() == "yuru");
    REQUIRE(ListenBrainz("bad", server.url() + "/1").validate() == std::nullopt);
    REQUIRE(server.requests()[0].path == "/1/validate-token");
}

TEST_CASE("ListenBrainz validate is nullopt on an error status", "[brainz]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 401}; });
    REQUIRE(ListenBrainz("tok", server.url() + "/1").validate() == std::nullopt);
}
