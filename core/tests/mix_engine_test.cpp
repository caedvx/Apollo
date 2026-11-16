// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "apollo/mix/mix_engine.hpp"
#include "fake_subsonic_api.hpp"
#include "fixtures.hpp"

using namespace apollo;

namespace {

using Batches = std::vector<std::vector<Song>>;

std::vector<std::string> idsOf(const std::vector<Song>& v) {
    std::vector<std::string> out;
    for (const auto& s : v) out.push_back(s.id);
    return out;
}

std::set<std::string> idSet(const std::vector<Song>& v) {
    const auto l = idsOf(v);
    return {l.begin(), l.end()};
}

Batches collect(MixEngine& engine, const std::string& seed, SeedType type, int count) {
    Batches batches;
    engine.instantMix(seed, type, count, [&](const std::vector<Song>& b) { batches.push_back(b); });
    return batches;
}

std::vector<Song> flatten(const Batches& batches) {
    std::vector<Song> out;
    for (const auto& b : batches) out.insert(out.end(), b.begin(), b.end());
    return out;
}

class RecordingHooks : public MixHooks {
public:
    bool offline = false;
    std::vector<Song> fallbackSongs;
    std::vector<std::tuple<SeedType, std::string, std::vector<Song>>> saved;

    void save(SeedType type, const std::string& seedId, const std::vector<Song>& songs) override {
        saved.emplace_back(type, seedId, songs);
    }
    std::vector<Song> fallback(SeedType, const std::string&, int count) override {
        const auto n = std::min<std::size_t>(fallbackSongs.size(), std::max(count, 0));
        return {fallbackSongs.begin(), fallbackSongs.begin() + n};
    }
    bool isOffline() override { return offline; }
};

class FakeTaste : public Taste {
public:
    std::set<std::string> buried;
    std::set<std::string> boost;
    std::set<std::string> picks;

    explicit FakeTaste(std::set<std::string> buried = {}, std::set<std::string> boost = {})
        : buried(std::move(buried)), boost(std::move(boost)) {}

    std::vector<Song> rank(const std::vector<Song>& candidates, int count) override {
        std::vector<Song> out;
        for (const auto& s : candidates) {
            if (buried.contains(s.id)) continue;
            if (static_cast<int>(out.size()) >= count) break;
            out.push_back(s);
        }
        return out;
    }
    std::unordered_set<std::string> boosted(const std::vector<Song>&) override { return {boost.begin(), boost.end()}; }
    void picked(const std::vector<std::string>& ids) override { picks.insert(ids.begin(), ids.end()); }
    void handQueued(const std::vector<std::string>& ids) override {
        for (const auto& id : ids) picks.erase(id);
    }
    bool isPicked(const std::string& id) override { return picks.contains(id); }
    void skipped(const Song&) override {}
    void playedThrough(const Song&) override {}
};

}  // namespace

TEST_CASE("track_seed_emits_seed_first_then_similar") {
    FakeSubsonicApi api;
    api.songs["s1"] = song("s1");
    api.similar["s1"] = songs("s", 2, 31);
    MixEngine engine{api};
    const auto batches = collect(engine, "s1", SeedType::Track, 30);
    REQUIRE(batches.size() == 2);
    CHECK(idsOf(batches[0]) == std::vector<std::string>{"s1"});
    CHECK(batches[1].size() == 29);
    const auto all = idsOf(flatten(batches));
    CHECK(all.size() == 30);
    CHECK(std::set<std::string>(all.begin(), all.end()).size() == all.size());
}

TEST_CASE("artist_seed_uses_similar_songs2_caps_at_count") {
    FakeSubsonicApi api;
    api.similar2["ar1"] = songs("x", 1, 40);
    MixEngine engine{api};
    const auto batches = collect(engine, "ar1", SeedType::Artist, 30);
    REQUIRE(batches.size() == 1);
    CHECK(batches[0].size() == 30);
    CHECK(std::ranges::any_of(api.calls, [](const std::string& c) { return c.starts_with("getSimilarSongs2:ar1"); }));
}

TEST_CASE("album_seed_album_then_top_up") {
    FakeSubsonicApi api;
    const auto albumSongs = songs("a", 1, 8);
    AlbumWithSongs al;
    al.album.id = "al1";
    al.songs = albumSongs;
    api.albums["al1"] = al;
    auto sim = songs("a", 1, 3);
    const auto far = songs("t", 1, 40);
    sim.insert(sim.end(), far.begin(), far.end());
    api.similar["al1"] = sim;
    MixEngine engine{api};
    const auto batches = collect(engine, "al1", SeedType::Album, 30);
    REQUIRE(batches.size() >= 2);
    CHECK(idsOf(batches[0]) == idsOf(albumSongs));
    const auto inAlbum = idSet(albumSongs);
    CHECK(std::ranges::none_of(batches[1], [&](const Song& s) { return inAlbum.contains(s.id); }));
    CHECK(flatten(batches).size() <= 30);
}

TEST_CASE("later_batches_never_repeat") {
    FakeSubsonicApi api;
    api.songs["s1"] = song("s1");
    api.similar["s1"] = {song("s1"), song("s2"), song("s2"), song("s3")};
    MixEngine engine{api};
    const auto all = idsOf(engine.instantMix("s1", SeedType::Track, 30));
    REQUIRE(all.size() == 3);
    CHECK(all.front() == "s1");
    CHECK(std::set<std::string>(all.begin() + 1, all.end()) == std::set<std::string>{"s2", "s3"});
}

TEST_CASE("empty_similar_track_seed_completes_with_seed_only") {
    FakeSubsonicApi api;
    api.songs["s1"] = song("s1");
    MixEngine engine{api};
    CHECK(idsOf(flatten(collect(engine, "s1", SeedType::Track, 30))) == std::vector<std::string>{"s1"});
    CHECK(idsOf(engine.instantMix("s1", SeedType::Track, 30)) == std::vector<std::string>{"s1"});
}

TEST_CASE("api_failure_uses_hooks_fallback") {
    FakeSubsonicApi api;
    api.failing = true;
    RecordingHooks hooks;
    hooks.fallbackSongs = songs("c", 1, 5);
    MixEngine engine{api, hooks};
    const auto batches = collect(engine, "s1", SeedType::Track, 30);
    REQUIRE(batches.size() == 1);
    CHECK(batches[0].size() == 5);
}

TEST_CASE("offline_skips_api") {
    FakeSubsonicApi api;
    RecordingHooks hooks;
    hooks.offline = true;
    hooks.fallbackSongs = songs("c", 1, 5);
    MixEngine engine{api, hooks};
    CHECK(engine.instantMix("ar1", SeedType::Artist, 30).size() == 5);
    CHECK(api.calls.empty());
}

TEST_CASE("success_calls_hooks_save") {
    FakeSubsonicApi api;
    api.similar2["ar1"] = songs("x", 1, 10);
    RecordingHooks hooks;
    MixEngine engine{api, hooks};
    engine.instantMix("ar1", SeedType::Artist, 30);
    REQUIRE(hooks.saved.size() == 1);
    CHECK(std::get<0>(hooks.saved[0]) == SeedType::Artist);
    CHECK(std::get<1>(hooks.saved[0]) == "ar1");
    CHECK(std::get<2>(hooks.saved[0]).size() == 10);
}

TEST_CASE("continuous_mix_artist_first_then_track_fallback") {
    FakeSubsonicApi api;
    api.similar["t1"] = songs("t", 1, 25);
    MixEngine engine{api};
    CHECK(engine.continuousMix("t1", "ar1", 25).size() == 25);
    CHECK(api.calls == std::vector<std::string>{"getSimilarSongs2:ar1:50", "getSimilarSongs:t1:50"});
    api.calls.clear();
    engine.continuousMix("t1", std::nullopt, 25);
    CHECK(api.calls == std::vector<std::string>{"getSimilarSongs:t1:50"});
}

TEST_CASE("same_seed_gives_different_mixes") {
    FakeSubsonicApi api;
    api.songs["s1"] = song("s1");
    api.similar["s1"] = songs("s", 2, 91);
    NoTaste none;
    MixEngine ea{api, noHooks(), none, 1};
    MixEngine eb{api, noHooks(), none, 2};
    const auto a = ea.instantMix("s1", SeedType::Track, 20);
    const auto b = eb.instantMix("s1", SeedType::Track, 20);
    CHECK(a.front().id == "s1");
    CHECK(idSet(a) != idSet(b));
}

TEST_CASE("closer_neighbours_come_up_more_often") {
    FakeSubsonicApi api;
    api.songs["s1"] = song("s1");
    api.similar["s1"] = songs("s", 2, 61);
    const auto near = idSet(songs("s", 2, 21));
    int nearHits = 0;
    int farHits = 0;
    for (std::uint64_t seed = 0; seed < 400; ++seed) {
        MixEngine engine{api, noHooks(), noTaste(), seed};
        const auto mix = engine.instantMix("s1", SeedType::Track, 20);
        for (std::size_t i = 1; i < mix.size(); ++i) (near.contains(mix[i].id) ? nearHits : farHits)++;
    }
    INFO("near=" << nearHits << " far=" << farHits);
    CHECK(nearHits > farHits);
}

TEST_CASE("ranked_handles_empty_and_count_zero") {
    FakeSubsonicApi api;
    api.songs["s1"] = song("s1");
    MixEngine engine{api, noHooks(), noTaste(), 1};
    CHECK(engine.ranked({}, 20).empty());
    CHECK(engine.ranked(songs("s", 1, 5), 0).empty());
    CHECK(idsOf(engine.instantMix("s1", SeedType::Track, 1)) == std::vector<std::string>{"s1"});
}

TEST_CASE("track_mix_over_fetches_and_ranks") {
    FakeSubsonicApi api;
    api.songs["s1"] = song("s1");
    api.similar["s1"] = songs("s", 2, 60);
    FakeTaste taste{{"s2"}};
    MixEngine engine{api, noHooks(), taste};
    const auto all = idsOf(engine.instantMix("s1", SeedType::Track, 10));
    CHECK(std::ranges::count(api.calls, "getSimilarSongs:s1:30") == 1);
    CHECK(std::ranges::find(all, "s2") == all.end());
    CHECK(all.size() == 10);
    CHECK(all.front() == "s1");
}

TEST_CASE("continuous_mix_ranks") {
    FakeSubsonicApi api;
    api.similar["t1"] = songs("c", 1, 10);
    FakeTaste taste{{"c1"}};
    MixEngine engine{api, noHooks(), taste};
    const auto out = engine.continuousMix("t1", std::nullopt, 5);
    CHECK(out.size() == 5);
    CHECK_FALSE(idSet(out).contains("c1"));
}

TEST_CASE("offline_fallback_ranks") {
    FakeSubsonicApi api;
    RecordingHooks hooks;
    hooks.offline = true;
    hooks.fallbackSongs = songs("o", 1, 40);
    FakeTaste taste{{"o1"}};
    MixEngine engine{api, hooks, taste};
    const auto out = engine.instantMix("s1", SeedType::Track, 4);
    CHECK_FALSE(idSet(out).contains("o1"));
    CHECK_FALSE(out.empty());
}

TEST_CASE("album_seed_songs_are_not_filtered") {
    FakeSubsonicApi api;
    const auto albumSongs = songs("a", 1, 4);
    AlbumWithSongs al;
    al.album.id = "al1";
    al.songs = albumSongs;
    api.albums["al1"] = al;
    FakeTaste taste{{"a1"}};
    MixEngine engine{api, noHooks(), taste};
    const auto batches = collect(engine, "al1", SeedType::Album, 30);
    REQUIRE_FALSE(batches.empty());
    CHECK(idsOf(batches[0]) == idsOf(albumSongs));
}

TEST_CASE("mixed_songs_are_marked_picked_seed_is_not") {
    FakeSubsonicApi api;
    api.songs["s1"] = song("s1");
    api.similar["s1"] = songs("s", 2, 5);
    FakeTaste taste;
    MixEngine engine{api, noHooks(), taste};
    engine.instantMix("s1", SeedType::Track, 10);
    CHECK_FALSE(taste.isPicked("s1"));
    CHECK(taste.isPicked("s3"));
}

TEST_CASE("boosted_songs_are_likelier_but_not_guaranteed") {
    FakeSubsonicApi api;
    api.songs["s1"] = song("s1");
    api.similar["s1"] = songs("s", 2, 31);
    int boostedHits = 0;
    int plainHits = 0;
    const int runs = 200;
    for (int seed = 0; seed < runs; ++seed) {
        FakeTaste taste{{}, {"s30"}};
        MixEngine engine{api, noHooks(), taste, static_cast<std::uint64_t>(seed)};
        const auto mix = idSet(engine.instantMix("s1", SeedType::Track, 10));
        if (mix.contains("s30")) ++boostedHits;
        if (mix.contains("s31")) ++plainHits;
    }
    INFO("boosted=" << boostedHits << " plain=" << plainHits);
    CHECK(boostedHits > plainHits);
    CHECK(boostedHits < runs);
}
