// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <mutex>
#include <thread>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/services/taste/file_taste_cache.hpp"
#include "apollo/taste/taste.hpp"
#include "apollo/taste/taste_sync.hpp"

namespace apollo::services {

/// Owns the listener's taste: the file cache, the TasteSync that mirrors it to Navidrome, and the LearningTaste that
/// mixes use. Records and flushes run on the service's own one-thread executor; a flush is posted every
/// `flushEvery` (free when nothing changed). Destroying the service first stops taking new jobs (a record posted
/// after that is dropped on purpose: the service is going away), stops the timer, flushes once more and waits for
/// every job already queued.
class TasteService {
public:
    static constexpr std::chrono::milliseconds FLUSH_EVERY{3000};

    TasteService(SubsonicApi& api, std::filesystem::path cacheFile,
                 std::chrono::milliseconds flushEvery = FLUSH_EVERY, Clock clock = currentTimeMs);
    ~TasteService();
    TasteService(const TasteService&) = delete;
    TasteService& operator=(const TasteService&) = delete;

    Taste& taste() { return taste_; }
    TasteSync& sync() { return sync_; }

    /// Takes these scores in place of the current ones (after an import replaced taste.json), on the service's
    /// thread after the records already queued. The next flush pushes them to Navidrome.
    void replace(TasteSnapshot snapshot);

private:
    /// Queues `job` unless shutdown has begun.
    void post(std::function<void()> job);
    void postFlush();

    FileTasteCache cache_;
    TasteSync sync_;
    Executor executor_;
    LearningTaste taste_;
    /// A flush is queued and hasn't run yet; the timer doesn't pile up more behind a slow one.
    std::atomic<bool> flushQueued_ = false;
    /// Guards `closing_`, so no job slips into the queue after the destructor's final flush.
    std::mutex postMutex_;
    bool closing_ = false;
    std::jthread timer_;
};

}  // namespace apollo::services
