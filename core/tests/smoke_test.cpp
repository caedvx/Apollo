// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <string>

#include "apollo/error.hpp"

TEST_CASE("api_error_carries_message") {
    apollo::ApiError e{"boom"};
    REQUIRE(std::string{e.what()} == "boom");
}

#include "fake_subsonic_api.hpp"
#include "fixtures.hpp"

TEST_CASE("fake_api_logs_calls") {
    FakeSubsonicApi api;
    api.similar["t1"] = songs("s", 1, 60);
    auto result = api.getSimilarSongs("t1", 50);
    REQUIRE(result.size() == 50);
    REQUIRE(result.front().id == "s1");
    REQUIRE(api.calls == std::vector<std::string>{"getSimilarSongs:t1:50"});
    api.failing = true;
    REQUIRE_THROWS_AS(api.getSimilarSongs("t1", 50), apollo::ApiError);
}
