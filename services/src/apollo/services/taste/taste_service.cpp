// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/taste/taste_service.hpp"

#include <condition_variable>
#include <mutex>

namespace apollo::services {

TasteService::TasteService(SubsonicApi& api, std::filesystem::path cacheFile, std::chrono::milliseconds flushEvery,
                           Clock clock)
    : cache_(std::move(cacheFile)),
      sync_(api, cache_, clock),
      taste_(sync_, [this](std::function<void()> job) { post(std::move(job)); }, clock) {
    postFlush();  // as the old app on start: pushes what the cache file held
    timer_ = std::jthread([this, flushEvery](std::stop_token stop) {
        std::mutex mutex;
        std::condition_variable_any wake;
        std::unique_lock lock(mutex);
        while (true) {
            // Nothing notifies `wake`: it only times out or wakes when the timer is stopped.
            wake.wait_for(lock, stop, flushEvery, [] { return false; });
            if (stop.stop_requested()) return;
            postFlush();
        }
    });
}

TasteService::~TasteService() {
    {
        std::scoped_lock lock(postMutex_);
        closing_ = true;
    }
    timer_.request_stop();
    timer_.join();
    // One thread runs jobs in order, so this flush comes after every record already queued.
    executor_.post([this] { sync_.flush(); });
    executor_.drain();
    executor_.stop();
}

void TasteService::replace(TasteSnapshot snapshot) {
    post([this, entries = std::move(snapshot.entries)] {
        sync_.record([&entries](const TasteState&) { return TasteState{entries}; });
    });
}

void TasteService::post(std::function<void()> job) {
    std::scoped_lock lock(postMutex_);
    if (closing_) return;
    executor_.post(std::move(job));
}

void TasteService::postFlush() {
    if (flushQueued_.exchange(true)) return;
    post([this] {
        flushQueued_ = false;
        sync_.flush();
    });
}

}  // namespace apollo::services
