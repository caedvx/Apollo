// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <stop_token>

#include "apollo/error.hpp"
#include "apollo/services/exec/cancel.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/services/net/http.hpp"
#include "fake_http_server.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace apollo::test;
using namespace std::chrono_literals;

TEST_CASE("get sends encoded query and returns body, status and headers", "[http]") {
    FakeHttpServer server([](const FakeRequest&) {
        return FakeResponse{.status = 200, .body = "hello", .headers = {{"X-Thing", "yes"}}};
    });
    HttpClient http;
    HttpReply reply = http.get(server.url() + "/rest/search3", {{"query", "a+b & Beyoncé"}}, {{"User-Agent", "Apollo"}});
    REQUIRE(reply.status == 200);
    REQUIRE(reply.body == "hello");
    REQUIRE(reply.header("x-thing") == "yes");
    auto requests = server.requests();
    REQUIRE(requests.size() == 1);
    REQUIRE(requests[0].path == "/rest/search3");
    REQUIRE(requests[0].param("query") == "a+b & Beyoncé");
    REQUIRE(requests[0].headers.at("user-agent") == "Apollo");
}

TEST_CASE("HTTP error statuses are returned, not thrown", "[http]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.status = 404, .body = "nope"}; });
    HttpClient http;
    HttpReply reply = http.get(server.url() + "/missing");
    REQUIRE(reply.status == 404);
    REQUIRE(reply.body == "nope");
}

TEST_CASE("postForm sends a form body", "[http]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{}; });
    HttpClient http;
    http.postForm(server.url() + "/rest/ping", {{"u", "Yuru"}, {"t", "x y"}});
    auto requests = server.requests();
    REQUIRE(requests[0].method == "POST");
    REQUIRE(requests[0].param("u") == "Yuru");
    REQUIRE(requests[0].param("t") == "x y");
}

TEST_CASE("unreachable server throws ApiError", "[http]") {
    HttpClient http;
    REQUIRE_THROWS_AS(http.get("http://127.0.0.1:1/"), ApiError);
}

TEST_CASE("timeout throws ApiError", "[http]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.delay = 2s}; });
    HttpClient http;
    REQUIRE_THROWS_AS(http.send({.url = server.url() + "/slow", .timeout = 200ms}), ApiError);
}

TEST_CASE("a stopped job aborts its request", "[http]") {
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.delay = 5s}; });
    Executor executor;
    std::stop_source source;
    std::atomic<bool> threw = false;
    auto start = std::chrono::steady_clock::now();
    executor.post(
        [&] {
            HttpClient http;
            try {
                http.get(server.url() + "/slow");
            } catch (const ApiError&) {
                threw = true;
            }
        },
        source.get_token());
    std::this_thread::sleep_for(100ms);
    source.request_stop();
    executor.drain();
    REQUIRE(threw);
    REQUIRE(std::chrono::steady_clock::now() - start < 3s);
}
