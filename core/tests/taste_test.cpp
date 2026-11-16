// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "apollo/taste/signals.hpp"
#include "apollo/taste/taste.hpp"
#include "apollo/taste/taste_json.hpp"
#include "apollo/taste/taste_sync.hpp"
#include "apollo/taste/taste_state.hpp"
#include "fake_subsonic_api.hpp"
#include "fixtures.hpp"

using namespace apollo;
using Catch::Approx;

namespace {

inline constexpr std::int64_t DAY = 86'400'000;
inline constexpr std::int64_t T0 = 1'000'000'000'000;

Song tsong(const std::string& id, std::optional<std::string> artistId = std::nullopt,
           std::optional<int> rating = std::nullopt, bool starred = false) {
    Song s = song(id, artistId ? artistId : std::optional<std::string>("art-" + id));
    s.userRating = rating;
    s.starred = starred;
    return s;
}

TasteEntry entry(double skip, double play, std::int64_t updatedMs) {
    TasteEntry e;
    e.skip = skip;
    e.play = play;
    e.updatedMs = updatedMs;
    return e;
}

std::vector<std::string> ids(const std::vector<Song>& v) {
    std::vector<std::string> out;
    for (const auto& s : v) out.push_back(s.id);
    return out;
}

std::unordered_set<std::string> keys(const TasteState& s) {
    std::unordered_set<std::string> out;
    for (const auto& [id, e] : s.entries()) out.insert(id);
    return out;
}

}  // namespace

TEST_CASE("early_skip_and_full_play_thresholds") {
    CHECK(signals::isEarlySkip(20'000, 300'000));
    CHECK_FALSE(signals::isEarlySkip(40'000, 300'000));
    CHECK_FALSE(signals::isEarlySkip(20'000, 60'000));
    CHECK(signals::isFullPlay(240'000, 300'000));
    CHECK_FALSE(signals::isFullPlay(200'000, 300'000));
    CHECK_FALSE(signals::isEarlySkip(1'000, 0));
}

TEST_CASE("skip_decays_by_half_every_14_days") {
    auto s = TasteState().skipped("a", T0);
    CHECK(s.decayed("a", T0 + taste_rules::HALF_LIFE_MS)->skip == Approx(0.5).margin(1e-9));
}

TEST_CASE("decay_clamps_negative_elapsed") {
    CHECK(taste_rules::decay(-5 * DAY) == 1.0);
}

TEST_CASE("two_skips_within_days_bury_one_does_not") {
    auto once = TasteState().skipped("a", T0);
    CHECK_FALSE(once.buried(T0).contains("a"));
    auto twice = once.skipped("a", T0 + DAY);
    CHECK(twice.buried(T0 + DAY).contains("a"));
    CHECK_FALSE(twice.buried(T0 + 40 * DAY).contains("a"));
}

TEST_CASE("rank_drops_banned_and_buried_keeps_order_otherwise") {
    auto state = TasteState().skipped("b", T0).skipped("b", T0);
    auto out = taste_rules::rank({tsong("a", {}, 1), tsong("b"), tsong("c"), tsong("d")}, state, T0, 2);
    CHECK(ids(out) == std::vector<std::string>{"c", "d"});
}

TEST_CASE("rank_moves_penalised_artist_to_end") {
    TasteState state;
    for (const char* id : {"x1", "x2", "x3"}) state = state.skipped(id, T0, "X").skipped(id, T0, "X");
    auto out = taste_rules::rank({tsong("x4", "X"), tsong("y1", "Y"), tsong("y2", "Y")}, state, T0, 3);
    CHECK(ids(out) == std::vector<std::string>{"y1", "y2", "x4"});
}

TEST_CASE("rank_leaves_played_and_starred_in_place") {
    auto state = TasteState().played("c", T0);
    auto out = taste_rules::rank({tsong("a"), tsong("b", {}, {}, true), tsong("c")}, state, T0, 3);
    CHECK(ids(out) == std::vector<std::string>{"a", "b", "c"});
}

TEST_CASE("boosted_are_played_or_starred") {
    auto state = TasteState().played("c", T0);
    auto out = taste_rules::boosted({tsong("a"), tsong("b", {}, {}, true), tsong("c")}, state, T0);
    CHECK(out == std::unordered_set<std::string>{"b", "c"});
}

TEST_CASE("few_survivors_top_up_with_buried_not_banned") {
    auto state = TasteState().skipped("b1", T0).skipped("b1", T0).skipped("b1", T0).skipped("b2", T0).skipped("b2", T0);
    auto out = taste_rules::rank({tsong("ok"), tsong("b1"), tsong("b2"), tsong("ban", {}, 1)}, state, T0, 4);
    CHECK(ids(out) == std::vector<std::string>{"ok", "b2", "b1"});
}

TEST_CASE("compacted_drops_faded_entries") {
    auto s = TasteState().skipped("old", T0).played("new", T0 + 200 * DAY);
    CHECK(keys(s.compacted(T0 + 200 * DAY)) == std::unordered_set<std::string>{"new"});
}

TEST_CASE("banned_toggle_and_reset") {
    auto s = TasteState().banned("a", T0, true, "ar");
    CHECK(s.bannedIds() == std::unordered_set<std::string>{"a"});
    CHECK(s.entries().at("a").artistId == "ar");
    CHECK(s.banned("a", T0, true).entries().size() == 1);
    CHECK(s.banned("a", T0, false).bannedIds().empty());
    CHECK(s.reset("a").entries().empty());
}

TEST_CASE("taste_json_matches_legacy_bytes") {
    const std::string text =
        R"({"entries":{"6zwp":{"p":1.0,"t":1793887711521,"a":"0DGq"},"0ExS":{"s":1.0,"t":1793832066647,"b":true}},)"
        R"("members":["0ExS"],"membersAtMs":1793832066647})";
    auto snap = snapshotFromJson(text);
    REQUIRE(snap);
    CHECK(snap->entries.size() == 2);
    const auto& a = snap->entries.at("6zwp");
    CHECK(a.play == 1.0);
    CHECK(a.skip == 0.0);
    CHECK(a.updatedMs == 1793887711521);
    CHECK(a.artistId == "0DGq");
    CHECK_FALSE(a.banned);
    const auto& b = snap->entries.at("0ExS");
    CHECK(b.skip == 1.0);
    CHECK(b.banned);
    CHECK_FALSE(b.artistId);
    CHECK(snap->members == std::set<std::string>{"0ExS"});
    CHECK(snap->membersAtMs == 1793832066647);

    TasteSnapshot one;
    one.entries["x"] = entry(1.0, 0, 1793832066647);
    CHECK(snapshotToJson(one) == R"({"entries":{"x":{"s":1.0,"t":1793832066647}},"members":[]})");

    TasteState wire(TasteState::Entries{{"x", entry(1.0, 0, 1793832066647)}});
    CHECK(encodeWire(wire) == R"({"e":{"x":{"s":1.0,"t":1793832066647}}})");
    CHECK(encodeWire(TasteState()) == "{}");
}

TEST_CASE("taste_json_full_entry_order_and_double_round_trip") {
    TasteSnapshot s;
    s.entries["k"] = entry(1.6312756356485507, 2.0, 1'800'000'000'000);
    s.entries["k"].artistId = "ar";
    s.entries["k"].banned = true;
    s.members = {"z", "a"};
    s.membersAtMs = 5;
    const auto json = snapshotToJson(s);
    CHECK(json == R"({"entries":{"k":{"s":1.6312756356485507,"p":2.0,"t":1800000000000,"a":"ar","b":true}},)"
                  R"("members":["a","z"],"membersAtMs":5})");
    auto back = snapshotFromJson(json);
    REQUIRE(back);
    CHECK(back->entries.at("k").skip == 1.6312756356485507);
    CHECK(back->members == s.members);
}

TEST_CASE("taste_json_decodes_sample_excerpt") {
    auto snap = snapshotFromJson(
        R"({"entries":{"6zwp":{"p":1.0,"t":1793887711521,"a":"0DGq"}},"members":[],"membersAtMs":0,"extra":{"x":1}})");
    REQUIRE(snap);
    CHECK(snap->entries.at("6zwp").play == 1.0);
    CHECK(snap->members.empty());
}

TEST_CASE("taste_json_tolerates_unknown_and_missing_keys") {
    auto snap = snapshotFromJson(R"({"entries":{"a":{"t":3,"zzz":true}},"members":[],"future":1})");
    REQUIRE(snap);
    CHECK(snap->membersAtMs == 0);
    CHECK(snap->entries.at("a").updatedMs == 3);

    auto wire = decodeWire(R"({"e":{"a":{"s":2,"t":3,"unknown":[1]}},"other":null})");
    CHECK(wire.entries().at("a").skip == 2.0);
    CHECK(wire.entries().at("a").updatedMs == 3);
}

TEST_CASE("taste_json_garbage_never_throws") {
    CHECK_FALSE(snapshotFromJson("not json"));
    CHECK_FALSE(snapshotFromJson("[1,2]"));
    CHECK_FALSE(snapshotFromJson(""));
    CHECK_FALSE(snapshotFromJson(R"({"entries":{"a":{"s":1}},"members":[]})"));
    CHECK_FALSE(snapshotFromJson(R"({"entries":[],"members":[]})"));
    CHECK(decodeWire("not json").entries().empty());
    CHECK(decodeWire(std::nullopt).entries().empty());
    CHECK(decodeWire("[]").entries().empty());
    CHECK(decodeWire(R"({"e":{"a":"oops"}})").entries().empty());
    CHECK(decodeWire(R"({"e":{"a":{"t":1}}})").entries().size() == 1);
    CHECK(decodeWire(R"({"v":2,"e":{"a":{"t":1}}})").entries().size() == 1);
}

TEST_CASE("merge_keeps_newer_per_song") {
    TasteState local(TasteState::Entries{{"a", entry(1.0, 0, 2)}, {"b", entry(1.0, 0, 1)}});
    TasteState remote(TasteState::Entries{
        {"a", entry(5.0, 0, 1)}, {"b", entry(5.0, 0, 3)}, {"c", entry(0, 1.0, 1)}});
    auto merged = merge(local, remote);
    CHECK(merged.entries().at("a").updatedMs == 2);
    CHECK(merged.entries().at("b").updatedMs == 3);
    CHECK(keys(merged) == std::unordered_set<std::string>{"a", "b", "c"});
}

namespace {

struct TasteRig {
    FakeSubsonicApi api;
    NoTasteCache cache;
    std::int64_t now = T0;
    TasteSync sync{api, cache, [this] { return now; }};
    std::vector<std::function<void()>> queued;
    LearningTaste taste{sync, [this](std::function<void()> job) { queued.push_back(std::move(job)); },
                        [this] { return now; }};

    void runQueued() {
        for (auto& job : queued) job();
        queued.clear();
    }
};

}  // namespace

TEST_CASE("learning_taste_bans_one_star_candidates_and_drops_them") {
    TasteRig rig;
    const std::vector<Song> candidates{tsong("a"), tsong("b", std::nullopt, 1), tsong("c")};
    const auto ranked = rig.taste.rank(candidates, 3);
    CHECK(ids(ranked) == std::vector<std::string>{"a", "c"});
    CHECK(rig.sync.state().bannedIds() == std::unordered_set<std::string>{"b"});
}

TEST_CASE("learning_taste_clears_a_ban_when_the_rating_is_cleared") {
    TasteRig rig;
    rig.taste.rank({tsong("b", std::nullopt, 1)}, 1);
    REQUIRE(rig.sync.state().bannedIds().contains("b"));
    const auto ranked = rig.taste.rank({tsong("b")}, 1);
    CHECK(rig.sync.state().bannedIds().empty());
    CHECK(ids(ranked) == std::vector<std::string>{"b"});
}

TEST_CASE("learning_taste_records_skips_and_plays_through_post") {
    TasteRig rig;
    rig.taste.skipped(tsong("s"));
    rig.taste.playedThrough(tsong("p"));
    CHECK(rig.queued.size() == 2);
    CHECK(rig.sync.state().entries().empty());
    rig.runQueued();
    const auto state = rig.sync.state();
    REQUIRE(state.entries().contains("s"));
    CHECK(state.entries().at("s").skip > 0);
    REQUIRE(state.entries().contains("p"));
    CHECK(state.entries().at("p").play > 0);
}

TEST_CASE("learning_taste_tracks_picked_songs_until_hand_queued") {
    TasteRig rig;
    rig.taste.picked({"x", "y"});
    CHECK(rig.taste.isPicked("x"));
    CHECK_FALSE(rig.taste.isPicked("z"));
    rig.taste.handQueued({"x"});
    CHECK_FALSE(rig.taste.isPicked("x"));
    CHECK(rig.taste.isPicked("y"));
}

TEST_CASE("invalid_utf8_in_an_id_is_replaced_not_thrown") {
    TasteEntry e = entry(1.0, 0.0, 5);
    e.artistId = std::string("bad\xff") + "id";
    const TasteState state{TasteState::Entries{{"x", e}}};
    CHECK_NOTHROW(encodeWire(state));
    CHECK_NOTHROW(snapshotToJson(TasteSnapshot{state.entries(), {}, 0}));
}
