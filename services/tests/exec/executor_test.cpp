// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <stop_token>
#include <vector>

#include "apollo/error.hpp"
#include "apollo/services/exec/cancel.hpp"
#include "apollo/services/exec/executor.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace std::chrono_literals;

TEST_CASE("single thread runs jobs in order", "[executor]") {
    Executor executor;
    std::vector<int> seen;
    for (int i = 0; i < 5; ++i) executor.post([&seen, i] { seen.push_back(i); });
    executor.drain();
    REQUIRE(seen == std::vector<int>{0, 1, 2, 3, 4});
}

TEST_CASE("a throwing job does not stop the next one", "[executor]") {
    Executor executor;
    bool ran = false;
    executor.post([] { throw ApiError{"boom"}; });
    executor.post([&] { ran = true; });
    executor.drain();
    REQUIRE(ran);
}

TEST_CASE("a job's own stop token wakes cancellableSleep", "[executor]") {
    Executor executor;
    std::stop_source source;
    std::atomic<bool> cancelled = false;
    auto start = std::chrono::steady_clock::now();
    executor.post(
        [&] {
            try {
                cancellableSleep(10s);
            } catch (const ApiError&) {
                cancelled = true;
            }
        },
        source.get_token());
    std::this_thread::sleep_for(50ms);
    source.request_stop();
    executor.drain();
    REQUIRE(cancelled);
    REQUIRE(std::chrono::steady_clock::now() - start < 2s);
}

TEST_CASE("destroying the executor stops a sleeping job", "[executor]") {
    std::atomic<bool> cancelled = false;
    auto start = std::chrono::steady_clock::now();
    {
        Executor executor;
        executor.post([&] {
            try {
                cancellableSleep(10s);
            } catch (const ApiError&) {
                cancelled = true;
            }
        });
        std::this_thread::sleep_for(50ms);
    }
    REQUIRE(cancelled);
    REQUIRE(std::chrono::steady_clock::now() - start < 2s);
}

TEST_CASE("outside a job nothing is stopped", "[cancel]") {
    REQUIRE_FALSE(currentStop().stop_requested());
    REQUIRE_NOTHROW(throwIfStopped());
    REQUIRE_NOTHROW(cancellableSleep(1ms));
}
