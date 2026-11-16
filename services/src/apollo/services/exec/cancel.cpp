// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/exec/cancel.hpp"

#include <condition_variable>
#include <mutex>
#include <utility>

#include "apollo/error.hpp"

namespace apollo::services {

namespace {
thread_local std::stop_token current;
}

std::stop_token currentStop() { return current; }

StopScope::StopScope(std::stop_token token) : previous_(std::exchange(current, std::move(token))) {}

StopScope::~StopScope() { current = std::move(previous_); }

void throwIfStopped() {
    if (current.stop_requested()) throw ApiError{"Cancelled"};
}

void cancellableSleep(std::chrono::milliseconds duration) {
    std::mutex mutex;
    std::condition_variable_any wake;
    std::unique_lock lock(mutex);
    // wait_for with a stop token returns early once stop is requested; nothing else ever notifies.
    wake.wait_for(lock, current, duration, [] { return false; });
    throwIfStopped();
}

}  // namespace apollo::services
