// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "apollo/mix/continuous_play.hpp"
#include "fake_subsonic_api.hpp"
#include "fixtures.hpp"

using namespace apollo;

namespace {

class FakeQueue : public QueueControl {
public:
    std::vector<Song> songs;
    std::vector<std::pair<int, int>> removed;
    int index;

    FakeQueue(std::vector<Song> initial, int index) : songs(std::move(initial)), index(index) {}

    int currentIndex() override { return index; }
    std::vector<std::string> queueIds() override {
        std::vector<std::string> ids;
        for (const auto& s : songs) ids.push_back(s.id);
        return ids;
    }
    void removeRange(int from, int toExclusive) override {
        removed.emplace_back(from, toExclusive);
        songs.erase(songs.begin() + from, songs.begin() + toExclusive);
        index -= toExclusive - from;
    }
    void enqueue(const std::vector<Song>& added) override { songs.insert(songs.end(), added.begin(), added.end()); }
};

class DropTaste : public NoTaste {
public:
    explicit DropTaste(std::string id) : id_(std::move(id)) {}
    std::vector<Song> rank(const std::vector<Song>& candidates, int) override {
        std::vector<Song> out;
        for (const auto& s : candidates)
            if (s.id != id_) out.push_back(s);
        return out;
    }

private:
    std::string id_;
};

inline constexpr ContinuousSettings DEFAULTS{true, true, 3};

bool called(const FakeSubsonicApi& api, const std::string& prefix) {
    return std::ranges::any_of(api.calls, [&](const std::string& c) { return c.starts_with(prefix); });
}

}  // namespace

TEST_CASE("purges played songs beyond keep", "[continuous]") {
    FakeSubsonicApi api;
    FakeQueue queue{songs("q", 0, 11), 10};
    api.similar["q10"] = songs("n", 1, 25);
    MixEngine engine{api};
    ContinuousPlay play{engine, api, [] { return DEFAULTS; }};
    play.topUp(queue, queue.songs[10]);
    REQUIRE(queue.removed == std::vector<std::pair<int, int>>{{0, 7}});
    REQUIRE(queue.songs[queue.index].id == "q10");
}

TEST_CASE("enqueues only songs not in queue", "[continuous]") {
    FakeSubsonicApi api;
    FakeQueue queue{songs("q", 0, 4), 0};
    api.similar["q0"] = songs("q", 0, 4);
    for (const auto& s : songs("n", 1, 20)) api.similar["q0"].push_back(s);
    MixEngine engine{api};
    ContinuousPlay play{engine, api, [] { return DEFAULTS; }};
    REQUIRE(play.topUp(queue, song("q0", std::nullopt)) == 20);
    REQUIRE(queue.songs.size() == 25);
}

TEST_CASE("random fallback when nothing new", "[continuous]") {
    FakeSubsonicApi api;
    FakeQueue queue{songs("q", 0, 4), 0};
    api.similar["q0"] = songs("q", 0, 4);
    api.random = songs("q", 1, 2);
    for (const auto& s : songs("r", 1, 23)) api.random.push_back(s);
    MixEngine engine{api};
    ContinuousPlay play{engine, api, [] { return DEFAULTS; }};
    REQUIRE(play.topUp(queue, song("q0", std::nullopt)) == 23);
    REQUIRE(called(api, "getRandomSongs:25"));
}

TEST_CASE("no fallback when disabled", "[continuous]") {
    FakeSubsonicApi api;
    FakeQueue queue{songs("q", 0, 4), 0};
    api.similar["q0"] = songs("q", 0, 4);
    MixEngine engine{api};
    ContinuousPlay play{engine, api, [] { return ContinuousSettings{true, false, 3}; }};
    REQUIRE(play.topUp(queue, song("q0", std::nullopt)) == 0);
    REQUIRE_FALSE(called(api, "getRandomSongs"));
}

TEST_CASE("concurrent calls run once", "[continuous][concurrent]") {
    FakeSubsonicApi api;
    api.similar["q0"] = songs("n", 1, 25);

    std::mutex m;
    std::condition_variable cv;
    bool entered = false;
    bool released = false;
    api.onSimilarSongs = [&] {
        std::unique_lock lock{m};
        entered = true;
        cv.notify_all();
        cv.wait_for(lock, std::chrono::seconds(10), [&] { return released; });
    };

    FakeQueue queue{songs("q", 0, 1), 0};
    MixEngine engine{api};
    ContinuousPlay play{engine, api, [] { return DEFAULTS; }};

    int first = -1;
    int second = -1;
    bool sawEntry = false;
    {
        std::jthread a{[&] { first = play.topUp(queue, song("q0", std::nullopt)); }};
        {
            std::unique_lock lock{m};
            sawEntry = cv.wait_for(lock, std::chrono::seconds(10), [&] { return entered; });
        }
        if (sawEntry) second = play.topUp(queue, song("q0", std::nullopt));
        {
            std::scoped_lock lock{m};
            released = true;
        }
        cv.notify_all();
    }

    REQUIRE(sawEntry);
    REQUIRE(second == 0);
    REQUIRE(first == 25);
    REQUIRE(std::ranges::count_if(api.calls, [](const std::string& c) { return c.starts_with("getSimilarSongs:"); }) == 1);
    auto ids = queue.queueIds();
    REQUIRE(std::set<std::string>(ids.begin(), ids.end()).size() == ids.size());
}

TEST_CASE("disabled returns zero", "[continuous]") {
    FakeSubsonicApi api;
    FakeQueue queue{songs("q", 0, 1), 0};
    MixEngine engine{api};
    ContinuousPlay play{engine, api, [] { return ContinuousSettings{false, true, 3}; }};
    REQUIRE(play.topUp(queue, song("q0")) == 0);
    REQUIRE(api.calls.empty());
}

TEST_CASE("random fallback goes through taste", "[continuous]") {
    FakeSubsonicApi api;
    FakeQueue queue{songs("q", 0, 4), 0};
    api.similar["q0"] = songs("q", 0, 4);
    api.random = songs("r", 1, 5);
    DropTaste taste{"r1"};
    MixEngine engine{api, noHooks(), taste};
    ContinuousPlay play{engine, api, [] { return DEFAULTS; }};
    REQUIRE(play.topUp(queue, song("q0", std::nullopt)) == 4);
    REQUIRE(std::ranges::none_of(queue.songs, [](const Song& s) { return s.id == "r1"; }));
}
