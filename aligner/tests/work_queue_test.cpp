// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <functional>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>

#include "aligner_test_support.hpp"
#include "apollo/aligner/work_queue.hpp"

using namespace apollo;
using namespace apollo::aligner;
using namespace apollo::test;
using namespace std::chrono_literals;

namespace {

constexpr std::int64_t MINUTE = 60'000;
constexpr std::int64_t HOUR = 60 * MINUTE;
constexpr std::int64_t DAY = 24 * HOUR;

/// Records which songs ran; songs in `failing` throw. `during` runs inside the job, while the song is RUNNING.
struct FakeJob : AlignRunner {
    RecordStore& store;
    const std::int64_t& now;
    std::vector<std::string> ran;
    std::set<std::string> failing;
    std::function<void(const Song&)> during;

    FakeJob(RecordStore& s, const std::int64_t& clock) : store(s), now(clock) {}

    AlignRecord run(const Song& song) override {
        ran.push_back(song.id);
        if (during) during(song);
        if (failing.contains(song.id)) throw AlignFailed("boom");
        AlignRecord r{.songId = song.id, .matchKey = matchKey(song), .sourceHash = "h",
                      .status = AlignStatus::Ready, .version = now};
        store.put(r);
        return r;
    }
};

struct FakeGpu : GpuGuard {
    bool busy = false;
    bool othersBusy() override { return busy; }
};

/// The queue driven by hand: a fake clock, and step() called directly instead of from the worker thread.
/// Walks run inline unless `holdWalks` is set, in which case they wait in `heldWalks`.
struct Harness {
    QTemporaryDir tmp;
    std::int64_t now = 0;
    RecordStore store;
    FakeJob job{store, now};
    FakeGpu gpu;
    std::vector<Song> library;
    std::function<std::vector<Song>()> libraryCall = [this] { return library; };
    bool holdWalks = false;
    std::vector<std::function<void()>> heldWalks;
    WorkQueue queue;

    explicit Harness(std::vector<Song> songs, int alignVersion = CURRENT_ALIGN_VERSION)
        : store(pathOf(tmp), alignVersion),
          library(std::move(songs)),
          queue(job, [this] { return libraryCall(); }, gpu, store, [this] { return now; },
                [this](std::function<void()> walk) {
                    if (holdWalks) heldWalks.push_back(std::move(walk));
                    else walk();
                }) {}

    /// Calls step() until the queue wants to wait, and returns how long it would wait.
    std::int64_t settle() {
        for (int i = 0; i < 100; ++i) {
            if (const std::int64_t wait = queue.step(); wait > 0) return wait;
        }
        FAIL("the queue never settled");
        return 0;
    }

    /// Moves the clock on and lets the queue catch up, like a worker waking from its sleep.
    void advance(std::int64_t ms) {
        const std::int64_t until = now + ms;
        while (true) {
            const std::int64_t wait = settle();
            if (wait == WorkQueue::UNTIL_WOKEN || now + wait > until) break;
            now += wait;
        }
        now = until;
        settle();
    }

    void put(const std::string& id, AlignStatus status, std::int64_t version, std::optional<float> mean = {},
             int alignVersion = 0) {
        store.put(AlignRecord{.songId = id, .matchKey = "k", .status = status, .meanScore = mean, .version = version,
                              .alignVersion = alignVersion});
    }
};

std::vector<Song> songs(std::initializer_list<const char*> ids) {
    std::vector<Song> out;
    for (const char* id : ids) out.push_back(song(id));
    return out;
}

using Ids = std::vector<std::string>;

}  // namespace

TEST_CASE("an asked-for song jumps the backfill", "[aligner][queue]") {
    Harness h(songs({"a", "b", "c"}));
    h.gpu.busy = true;
    REQUIRE(h.settle() == 30'000);
    h.queue.prioritise(song("c"));
    h.gpu.busy = false;
    h.settle();
    REQUIRE(h.job.ran == Ids{"c", "a", "b"});
}

TEST_CASE("the newest request goes first", "[aligner][queue]") {
    Harness h({});
    h.settle();
    h.queue.prioritise(song("x"));
    h.queue.prioritise(song("y"));
    h.settle();
    REQUIRE(h.job.ran == Ids{"y", "x"});
}

TEST_CASE("a duplicate request is queued once; status follows the song", "[aligner][queue]") {
    Harness h({});
    h.settle();
    h.job.during = [&](const Song& s) {
        if (s.id != "x") return;
        REQUIRE(h.queue.status("x") == QueueStatus::Running);
        h.queue.prioritise(song("x"));
        h.queue.prioritise(song("y"));
        h.queue.prioritise(song("y"));
        REQUIRE(h.queue.status("y") == QueueStatus::Queued);
    };
    h.queue.prioritise(song("x"));
    REQUIRE(h.queue.status("x") == QueueStatus::Queued);
    h.settle();
    REQUIRE(h.job.ran == Ids{"x", "y"});
    REQUIRE(h.queue.status("x") == QueueStatus::Idle);
}

TEST_CASE("backfill skips current records and retries old NO_LYRICS", "[aligner][queue]") {
    Harness h(songs({"ready", "none", "oldNone", "missing"}));
    h.put("ready", AlignStatus::Ready, 0);
    h.now = 8 * DAY;
    h.put("none", AlignStatus::NoLyrics, h.now);
    h.put("oldNone", AlignStatus::NoLyrics, 0);
    h.settle();
    REQUIRE(h.job.ran == Ids{"oldNone", "missing"});
}

TEST_CASE("backfill pauses while the GPU is busy, asked-for songs still run", "[aligner][queue]") {
    Harness h(songs({"a"}));
    h.gpu.busy = true;
    h.advance(100'000);
    REQUIRE(h.job.ran.empty());
    h.queue.prioritise(song("p"));
    h.settle();
    REQUIRE(h.job.ran == Ids{"p"});
    h.gpu.busy = false;
    h.advance(30'001);
    REQUIRE(h.job.ran == Ids{"p", "a"});
}

TEST_CASE("a failed song doesn't stop the queue and is retried after a day", "[aligner][queue]") {
    Harness h(songs({"bad", "good"}));
    h.job.failing = {"bad"};
    h.settle();
    REQUIRE(h.job.ran == Ids{"bad", "good"});
    h.advance(7 * HOUR);  // the 6 h re-walk skips it: it failed less than a day ago
    REQUIRE(h.job.ran == Ids{"bad", "good"});
    h.advance(24 * HOUR);
    REQUIRE(h.job.ran == Ids{"bad", "good", "bad"});
    h.advance(10 * MINUTE);
    h.queue.prioritise(song("bad"));
    h.settle();
    REQUIRE(h.job.ran.size() == 4);
}

TEST_CASE("a failed song asked for again runs at most every ten minutes", "[aligner][queue]") {
    Harness h({});
    h.job.failing = {"bad"};
    h.queue.prioritise(song("bad"));
    h.settle();
    REQUIRE(h.job.ran.size() == 1);
    h.advance(9 * MINUTE);
    h.queue.prioritise(song("bad"));
    h.settle();
    REQUIRE(h.job.ran.size() == 1);
    h.advance(MINUTE);
    h.queue.prioritise(song("bad"));
    h.settle();
    REQUIRE(h.job.ran.size() == 2);
}

TEST_CASE("asked-for songs run while a library walk is still going", "[aligner][queue]") {
    Harness h(songs({"a"}));
    h.holdWalks = true;
    REQUIRE(h.settle() == WorkQueue::UNTIL_WOKEN);
    h.queue.prioritise(song("p"));
    h.settle();
    REQUIRE(h.job.ran == Ids{"p"});
    REQUIRE(h.heldWalks.size() == 1);
    h.heldWalks.front()();
    h.settle();
    REQUIRE(h.job.ran == Ids{"p", "a"});
}

TEST_CASE("a failed library walk is retried after five minutes", "[aligner][queue]") {
    Harness h({});
    int calls = 0;
    h.libraryCall = [&] {
        if (calls++ == 0) throw std::runtime_error("timeout for http://nas/rest/getAlbum?u=Yuru&t=secret&s=salt");
        return songs({"a"});
    };
    REQUIRE(h.settle() == 5 * MINUTE);
    REQUIRE(calls == 1);
    h.advance(4 * MINUTE);
    REQUIRE(h.job.ran.empty());
    h.advance(61'000);
    REQUIRE(calls == 2);
    REQUIRE(h.job.ran == Ids{"a"});
}

TEST_CASE("backfill redoes alignments from an older align version only", "[aligner][queue]") {
    Harness h(songs({"oldReady", "oldRejected", "hand", "current", "none", "unsupported"}), 1);
    h.put("oldReady", AlignStatus::Ready, 0, 0.6f);
    h.put("oldRejected", AlignStatus::Rejected, 0, 0.1f);
    h.put("hand", AlignStatus::Ready, 0);
    h.put("current", AlignStatus::Ready, 0, 0.6f, 1);
    h.put("none", AlignStatus::NoLyrics, 0);
    h.put("unsupported", AlignStatus::UnsupportedLanguage, 0);
    h.settle();
    REQUIRE(h.job.ran == Ids{"oldReady", "oldRejected"});
}

TEST_CASE("without backfill the library is never walked", "[aligner][queue]") {
    Harness h(songs({"a"}));
    h.libraryCall = [] () -> std::vector<Song> { FAIL("walked"); return {}; };
    // step() only checks the flag set by start(); start the real worker and stop it straight away to set it.
    h.queue.start(false);
    h.queue.stop();
    REQUIRE(h.queue.step() == WorkQueue::UNTIL_WOKEN);
}

TEST_CASE("the worker thread wakes for a request and stops promptly", "[aligner][queue]") {
    QTemporaryDir tmp;
    RecordStore store(pathOf(tmp));
    const std::int64_t now = 0;
    FakeJob job(store, now);
    std::atomic<int> runs = 0;
    job.during = [&](const Song&) { ++runs; };
    FakeGpu gpu;
    WorkQueue queue(job, [] { return std::vector<Song>{}; }, gpu, store);
    queue.start();
    std::this_thread::sleep_for(50ms);  // let it walk the (empty) library and go to sleep
    queue.prioritise(song("p"));
    for (int i = 0; i < 100 && runs == 0; ++i) std::this_thread::sleep_for(20ms);
    REQUIRE(runs == 1);
    const auto started = std::chrono::steady_clock::now();
    queue.stop();
    REQUIRE(std::chrono::steady_clock::now() - started < 2s);
}
