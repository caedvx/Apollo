// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <unistd.h>

#include "apollo/aligner/gpu_guard.hpp"

using namespace apollo::aligner;

TEST_CASE("GPU guard: only big foreign processes count", "[aligner][gpu]") {
    REQUIRE_FALSE(othersUsingGpu("5915, 167\n6001, 240\n", {}, 1024));
    REQUIRE(othersUsingGpu("5915, 167\n7000, 5800\n", {}, 1024));
    REQUIRE_FALSE(othersUsingGpu("7000, 5800\n", {7000}, 1024));
    REQUIRE(othersUsingGpu("7000, [N/A]\n", {}, 1024));
    REQUIRE_FALSE(othersUsingGpu("", {}, 1024));
    REQUIRE_FALSE(othersUsingGpu("No running processes found\n", {}, 1024));
}

TEST_CASE("own process tree includes this process", "[aligner][gpu]") {
    REQUIRE(ownProcessTree().contains(::getpid()));
}
