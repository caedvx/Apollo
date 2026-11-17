// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "apollo/aligner/align_job.hpp"
#include "apollo/aligner/gpu_guard.hpp"
#include "apollo/aligner/record_store.hpp"
#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/exec/executor.hpp"

namespace apollo::aligner {

enum class QueueStatus { Queued, Running, Idle };

/// How often things are retried, in milliseconds.
struct QueueTimings {
    std::int64_t rewalkMs = 6 * 3'600'000LL;
    std::int64_t noLyricsRetryMs = 7 * 86'400'000LL;
    std::int64_t failureBackoffMs = 24 * 3'600'000LL;
    std::int64_t gpuPollMs = 30'000;
    std::int64_t walkRetryMs = 5 * 60'000;
    std::int64_t priorityRetryMs = 10 * 60'000;
};

/// Every song in the library, album by album.
std::vector<Song> walkLibrary(SubsonicApi& api);

/// Decides which song to align next. Songs a client asks for (priority, newest request first) always go before
/// the backfill, the songs a library walk found without a current record. The backfill pauses while another
/// process uses the GPU; a song that failed is left alone for a day (ten minutes when a client asks again).
///
/// One worker thread runs step() in a loop and sleeps for as long as it says, waking early when a song is
/// prioritised or a walk ends. Library walks run on a second thread, so asked-for songs aren't held up by a
/// slow server.
class WorkQueue {
public:
    using Library = std::function<std::vector<Song>()>;
    /// Starts a library walk off the worker thread. Tests pass one that runs it inline, or holds it back.
    using Spawn = std::function<void(std::function<void()>)>;

    /// step()'s answer when there is nothing to do until something wakes the queue.
    static constexpr std::int64_t UNTIL_WOKEN = std::numeric_limits<std::int64_t>::max();

    WorkQueue(AlignRunner& job, Library library, GpuGuard& gpu, RecordStore& store, Clock clock = systemMillis,
              Spawn spawn = {}, QueueTimings timings = {});
    ~WorkQueue();
    WorkQueue(const WorkQueue&) = delete;
    WorkQueue& operator=(const WorkQueue&) = delete;

    void prioritise(const Song& song);
    QueueStatus status(const std::string& songId) const;

    /// Starts the worker thread. `backfill` false runs asked-for songs only and never walks the library.
    void start(bool backfill = true);
    /// Stops the worker and any walk; a running alignment is killed. The queue can't be started again.
    void stop();

    /// One pass of the worker loop: runs at most one song, or starts a walk. Returns how many milliseconds to
    /// wait before the next pass: 0 for straight away, UNTIL_WOKEN for until prioritise() or a walk wakes it.
    std::int64_t step();

private:
    std::optional<Song> takePriority();
    void startWalk();
    void walk();
    /// Not failed recently, and either never done, outdated, or NO_LYRICS long enough ago to look again.
    bool wanted(const Song& song);
    void execute(const Song& song);
    void wake();
    void loop();

    AlignRunner& job_;
    Library library_;
    GpuGuard& gpu_;
    RecordStore& store_;
    Clock clock_;
    Spawn spawn_;
    QueueTimings timings_;
    bool backfillEnabled_ = true;

    mutable std::mutex mutex_;
    std::condition_variable_any wakeUp_;
    bool woken_ = false;
    std::deque<Song> priority_;
    std::deque<Song> backfill_;
    std::map<std::string, std::int64_t> failedAt_;
    std::optional<std::string> running_;
    bool walking_ = false;
    std::int64_t nextWalkAt_ = 0;

    // Declared last so they are stopped and joined first, while everything they use still exists.
    services::Executor walker_{1};
    services::Executor worker_{1};
};

}  // namespace apollo::aligner
