// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <variant>

#include "aligner_test_support.hpp"
#include "apollo/aligner/aging_lyrics_store.hpp"

using namespace apollo;
using namespace apollo::aligner;
using namespace apollo::test;

namespace {

constexpr std::int64_t DAY = 86'400'000;

struct Cache {
    QTemporaryDir tmp;
    AgingLyricsStore store{pathOf(tmp)};

    /// Sets the file's time `ms` into the past.
    void age(const std::string& id, std::int64_t ms) {
        const auto then = std::chrono::system_clock::now() - std::chrono::milliseconds(ms);
        std::filesystem::last_write_time(pathOf(tmp) / (id + ".json"),
                                         std::chrono::clock_cast<std::chrono::file_clock>(then));
    }
};

}  // namespace

TEST_CASE("a fresh miss stays a miss, an old one reads as unknown", "[aligner][cache]") {
    Cache cache;
    cache.store.put(song("a"), LyricsStore::NotFound{});
    cache.age("a", 6 * DAY);
    const auto fresh = cache.store.get("a");
    REQUIRE(fresh);
    REQUIRE(std::holds_alternative<LyricsStore::NotFound>(*fresh));

    cache.store.put(song("b"), LyricsStore::NotFound{});
    cache.age("b", 8 * DAY);
    REQUIRE_FALSE(cache.store.get("b"));
}

TEST_CASE("found lyrics never expire; unknown songs are unknown", "[aligner][cache]") {
    Cache cache;
    const Lyrics lyrics{true, {LyricLine{0, "hi", std::nullopt}}};
    cache.store.put(song("c"), LyricsStore::Found{lyrics, true});
    cache.age("c", 30 * DAY);
    const auto entry = cache.store.get("c");
    REQUIRE(entry);
    REQUIRE(std::get<LyricsStore::Found>(*entry).lyrics == lyrics);
    REQUIRE_FALSE(cache.store.get("nope"));
}
