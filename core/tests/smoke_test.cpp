// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <string>

#include "apollo/error.hpp"

TEST_CASE("api_error_carries_message") {
    apollo::ApiError e{"boom"};
    REQUIRE(std::string{e.what()} == "boom");
}
