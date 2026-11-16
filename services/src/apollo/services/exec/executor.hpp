// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

namespace apollo::services {

/// Worker threads for core's blocking calls, so they never run on the UI thread. With one thread, jobs run strictly
/// in the order posted. Each job runs inside a StopScope that stops when the executor stops or when its own
/// `jobStop` does, so HTTP calls and cancellableSleep inside it give up early. A job that throws is logged and dropped.
class Executor {
public:
    using Job = std::function<void()>;

    explicit Executor(int threads = 1);
    /// Stops: running jobs are asked to stop, jobs not yet started are dropped, threads are joined.
    ~Executor();
    Executor(const Executor&) = delete;
    Executor& operator=(const Executor&) = delete;

    void post(Job job, std::stop_token jobStop = {});
    /// Blocks until every job posted so far has finished.
    void drain();
    void stop();

private:
    struct Entry {
        Job job;
        std::stop_token stop;
    };

    void run(std::stop_token stop);

    std::mutex mutex_;
    std::condition_variable_any changed_;
    std::deque<Entry> queue_;
    int running_ = 0;
    std::stop_source stop_;
    std::vector<std::jthread> threads_;
};

}  // namespace apollo::services
