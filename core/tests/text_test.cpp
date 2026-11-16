// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include "apollo/text.hpp"

using namespace apollo;

TEST_CASE("ascii_trim_and_case") {
    CHECK(ascii::trim(" \t Hello \r\n") == "Hello");
    CHECK(ascii::trim("   ").empty());
    CHECK(ascii::isSpace('\v'));
    CHECK_FALSE(ascii::isSpace('x'));
    CHECK(ascii::lowerAscii("The ÄB") == "the Äb");
    CHECK(ascii::upperAscii("all, l") == "ALL, L");
}
