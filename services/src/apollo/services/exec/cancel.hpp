// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <chrono>
#include <stop_token>

namespace apollo::services {

/// The stop token of the job running on this thread. Outside a StopScope it never stops.
/// Core's interfaces have no stop parameter, so the Qt implementations (HTTP, sleeps) ask this instead.
std::stop_token currentStop();

/// Makes `token` the current one on this thread until the scope ends, then restores the previous one.
class StopScope {
public:
    explicit StopScope(std::stop_token token);
    ~StopScope();
    StopScope(const StopScope&) = delete;
    StopScope& operator=(const StopScope&) = delete;

private:
    std::stop_token previous_;
};

/// Throws ApiError("Cancelled") when the current job has been asked to stop.
void throwIfStopped();

/// Sleeps like std::this_thread::sleep_for, but wakes early and throws ApiError("Cancelled") when the current job is
/// stopped. Matches LyricsFinder's `sleep` parameter.
void cancellableSleep(std::chrono::milliseconds duration);

}  // namespace apollo::services
