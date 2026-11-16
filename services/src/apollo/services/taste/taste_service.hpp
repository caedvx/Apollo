// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/services/taste/file_taste_cache.hpp"
#include "apollo/taste/taste.hpp"
#include "apollo/taste/taste_sync.hpp"

namespace apollo::services {

/// Owns the listener's taste: the file cache, the TasteSync that mirrors it to Navidrome, and the LearningTaste that
/// mixes use. Records and flushes run on the service's own one-thread executor; a flush is posted every
/// `flushEvery` (free when nothing changed). Destroying the service stops the timer, waits for queued records,
/// then flushes once more.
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

private:
    void postFlush();

    FileTasteCache cache_;
    TasteSync sync_;
    Executor executor_;
    LearningTaste taste_;
    /// A flush is queued and hasn't run yet; the timer doesn't pile up more behind a slow one.
    std::atomic<bool> flushQueued_ = false;
    std::jthread timer_;
};

}  // namespace apollo::services
