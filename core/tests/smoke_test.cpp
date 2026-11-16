// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <string>
#include <vector>

#include "apollo/error.hpp"
#include "fake_subsonic_api.hpp"
#include "fixtures.hpp"

TEST_CASE("api_error_carries_message") {
    apollo::ApiError e{"boom"};
    REQUIRE(std::string{e.what()} == "boom");
}

TEST_CASE("fake_api_logs_calls") {
    FakeSubsonicApi api;
    api.similar["t1"] = songs("s", 1, 60);
    auto result = api.getSimilarSongs("t1", 50);
    REQUIRE(result.size() == 50);
    REQUIRE(result.front().id == "s1");
    REQUIRE(api.calls == std::vector<std::string>{"getSimilarSongs:t1:50"});
    REQUIRE_THROWS_WITH(api.getSong("missing"), "not found: missing");
    REQUIRE_THROWS_WITH(api.getAlbum("missing"), "not found: missing");
    api.failing = true;
    REQUIRE_THROWS_AS(api.getSimilarSongs("t1", 50), apollo::ApiError);
}
