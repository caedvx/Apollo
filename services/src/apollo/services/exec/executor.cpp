// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/exec/executor.hpp"

#include <QtGlobal>
#include <exception>
#include <optional>

#include "apollo/services/exec/cancel.hpp"

namespace apollo::services {

Executor::Executor(int threads) {
    for (int i = 0; i < threads; ++i) {
        threads_.emplace_back([this](std::stop_token) { run(stop_.get_token()); });
    }
}

Executor::~Executor() { stop(); }

void Executor::post(Job job, std::stop_token jobStop) {
    {
        std::lock_guard lock(mutex_);
        if (stop_.stop_requested()) return;
        queue_.push_back({std::move(job), std::move(jobStop)});
    }
    changed_.notify_all();
}

void Executor::drain() {
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [this] { return (queue_.empty() && running_ == 0) || stop_.stop_requested(); });
}

void Executor::stop() {
    {
        std::lock_guard lock(mutex_);
        stop_.request_stop();
        queue_.clear();
    }
    changed_.notify_all();
    threads_.clear();  // jthread joins on destruction
}

void Executor::run(std::stop_token stop) {
    while (true) {
        Entry entry;
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, stop, [this] { return !queue_.empty(); });
            if (stop.stop_requested()) return;
            entry = std::move(queue_.front());
            queue_.pop_front();
            ++running_;
        }
        // One stop source per job, stopped by either the executor's token or the job's own.
        std::stop_source jobSource;
        std::stop_callback onExecutorStop(stop, [&] { jobSource.request_stop(); });
        std::optional<std::stop_callback<std::function<void()>>> onJobStop;
        if (entry.stop.stop_possible()) onJobStop.emplace(entry.stop, [&] { jobSource.request_stop(); });
        {
            StopScope scope(jobSource.get_token());
            try {
                entry.job();
            } catch (const std::exception& e) {
                qWarning("Executor job failed: %s", e.what());
            } catch (...) {
                qWarning("Executor job failed");
            }
        }
        {
            std::lock_guard lock(mutex_);
            --running_;
        }
        changed_.notify_all();
    }
}

}  // namespace apollo::services
