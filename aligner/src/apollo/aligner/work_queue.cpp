// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/work_queue.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <utility>

#include "apollo/services/exec/cancel.hpp"

namespace apollo::aligner {

namespace {

constexpr int PAGE = 500;

bool hasId(const std::deque<Song>& songs, const std::string& id) {
    return std::ranges::any_of(songs, [&](const Song& s) { return s.id == id; });
}

}  // namespace

std::vector<Song> walkLibrary(SubsonicApi& api) {
    std::vector<Song> songs;
    for (int offset = 0;; ) {
        const std::vector<Album> page = api.getAlbumList2("alphabeticalByName", PAGE, offset);
        for (const Album& album : page) {
            const AlbumWithSongs full = api.getAlbum(album.id);
            songs.insert(songs.end(), full.songs.begin(), full.songs.end());
        }
        if (std::ssize(page) < PAGE) break;
        offset += static_cast<int>(page.size());
    }
    return songs;
}

WorkQueue::WorkQueue(AlignRunner& job, Library library, GpuGuard& gpu, RecordStore& store, Clock clock, Spawn spawn,
                     QueueTimings timings)
    : job_(job),
      library_(std::move(library)),
      gpu_(gpu),
      store_(store),
      clock_(std::move(clock)),
      spawn_(std::move(spawn)),
      timings_(timings) {
    if (!spawn_) spawn_ = [this](std::function<void()> walk) { walker_.post(std::move(walk)); };
}

WorkQueue::~WorkQueue() { stop(); }

void WorkQueue::prioritise(const Song& song) {
    {
        std::lock_guard lock(mutex_);
        const auto failed = failedAt_.find(song.id);
        if (failed != failedAt_.end() && clock_() - failed->second < timings_.priorityRetryMs) return;
        if (running_ == song.id || hasId(priority_, song.id)) return;
        std::erase_if(backfill_, [&](const Song& s) { return s.id == song.id; });
        priority_.push_front(song);
    }
    wake();
}

QueueStatus WorkQueue::status(const std::string& songId) const {
    std::lock_guard lock(mutex_);
    if (running_ == songId) return QueueStatus::Running;
    if (hasId(priority_, songId) || hasId(backfill_, songId)) return QueueStatus::Queued;
    return QueueStatus::Idle;
}

void WorkQueue::start(bool backfill) {
    backfillEnabled_ = backfill;
    worker_.post([this] { loop(); });
}

void WorkQueue::stop() {
    worker_.stop();
    walker_.stop();
}

void WorkQueue::wake() {
    {
        std::lock_guard lock(mutex_);
        woken_ = true;
    }
    wakeUp_.notify_all();
}

void WorkQueue::loop() {
    const std::stop_token stop = services::currentStop();
    while (!stop.stop_requested()) {
        const std::int64_t pause = step();
        std::unique_lock lock(mutex_);
        const auto wasWoken = [this] { return woken_; };
        if (pause == UNTIL_WOKEN) wakeUp_.wait(lock, stop, wasWoken);
        else if (pause > 0) wakeUp_.wait_for(lock, stop, std::chrono::milliseconds(pause), wasWoken);
        woken_ = false;
    }
}

std::optional<Song> WorkQueue::takePriority() {
    std::lock_guard lock(mutex_);
    if (priority_.empty()) return std::nullopt;
    Song next = std::move(priority_.front());
    priority_.pop_front();
    running_ = next.id;
    return next;
}

std::int64_t WorkQueue::step() {
    if (const auto asked = takePriority()) {
        execute(*asked);
        return 0;
    }
    if (!backfillEnabled_) return UNTIL_WOKEN;

    bool walking = false;
    bool empty = false;
    std::int64_t nextWalkAt = 0;
    {
        std::lock_guard lock(mutex_);
        walking = walking_;
        empty = backfill_.empty();
        nextWalkAt = nextWalkAt_;
    }
    if (!walking && nextWalkAt <= clock_()) {
        startWalk();
        return 0;
    }
    if (empty) return walking ? UNTIL_WOKEN : nextWalkAt - clock_();
    if (gpu_.othersBusy()) return timings_.gpuPollMs;

    std::optional<Song> song;
    {
        std::lock_guard lock(mutex_);
        // A song may have been asked for while the GPU was checked; it goes first.
        if (priority_.empty() && !backfill_.empty()) {
            song = std::move(backfill_.front());
            backfill_.pop_front();
            running_ = song->id;
        }
    }
    if (!song) return 0;
    if (wanted(*song)) {
        execute(*song);
    } else {
        std::lock_guard lock(mutex_);
        running_.reset();
    }
    return 0;
}

void WorkQueue::startWalk() {
    {
        std::lock_guard lock(mutex_);
        walking_ = true;
    }
    spawn_([this] { walk(); });
}

void WorkQueue::walk() {
    try {
        std::vector<Song> songs = library_();
        std::erase_if(songs, [this](const Song& s) { return !wanted(s); });
        std::lock_guard lock(mutex_);
        backfill_.clear();
        for (Song& s : songs) {
            if (!hasId(priority_, s.id) && running_ != s.id) backfill_.push_back(std::move(s));
        }
        nextWalkAt_ = clock_() + timings_.rewalkMs;
    } catch (const std::exception&) {
        // No message: it can hold a request URL, and with it the Subsonic token.
        std::fputs("library walk failed\n", stderr);
        std::lock_guard lock(mutex_);
        nextWalkAt_ = clock_() + timings_.walkRetryMs;
    }
    {
        std::lock_guard lock(mutex_);
        walking_ = false;
    }
    wake();
}

bool WorkQueue::wanted(const Song& song) {
    const std::int64_t now = clock_();
    {
        std::lock_guard lock(mutex_);
        const auto failed = failedAt_.find(song.id);
        if (failed != failedAt_.end() && now - failed->second < timings_.failureBackoffMs) return false;
    }
    const auto record = store_.get(song.id);
    if (!record) return true;
    if (outdated(*record, store_.alignVersion())) return true;
    return record->status == AlignStatus::NoLyrics && now - record->version > timings_.noLyricsRetryMs;
}

void WorkQueue::execute(const Song& song) {
    bool ok = false;
    try {
        job_.run(song);
        ok = true;
    } catch (const std::exception&) {
        // The runner logs the reason. A stop isn't the song's fault, so it isn't held against it.
    }
    std::lock_guard lock(mutex_);
    if (ok) failedAt_.erase(song.id);
    else if (!services::currentStop().stop_requested()) failedAt_[song.id] = clock_();
    running_.reset();
}

}  // namespace apollo::aligner
