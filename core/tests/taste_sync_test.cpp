// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <optional>
#include <set>
#include <string>

#include "apollo/taste/taste_sync.hpp"
#include "fake_subsonic_api.hpp"

using namespace apollo;

namespace {

inline constexpr std::int64_t T0 = 1'000'000'000'000;
inline constexpr std::int64_t DAY = 86'400'000;

class MemCache : public TasteCache {
public:
    explicit MemCache(std::optional<TasteSnapshot> snap = std::nullopt) : snap_(std::move(snap)) {}
    std::optional<TasteSnapshot> load() override { return snap_; }
    void save(const TasteSnapshot& snapshot) override { snap_ = snapshot; }

private:
    std::optional<TasteSnapshot> snap_;
};

Clock fixed(std::int64_t now) {
    return [now] { return now; };
}

void addPlaylist(FakeSubsonicApi& api, const std::string& id, std::vector<std::string> songIds,
                 std::optional<std::string> comment) {
    PlaylistWithSongs pl;
    pl.playlist.id = id;
    pl.playlist.name = std::string{BURIED_PLAYLIST};
    pl.playlist.comment = std::move(comment);
    for (auto& sid : songIds) {
        Song s;
        s.id = sid;
        pl.songs.push_back(s);
    }
    api.playlists[id] = pl;
}

std::set<std::string> ids(const PlaylistWithSongs& pl) {
    std::set<std::string> out;
    for (const auto& s : pl.songs) out.insert(s.id);
    return out;
}

TasteEntry entry(double skip, double play, std::int64_t updatedMs) {
    TasteEntry e;
    e.skip = skip;
    e.play = play;
    e.updatedMs = updatedMs;
    return e;
}

}  // namespace

TEST_CASE("first_use_creates_playlist_with_buried_and_banned_songs") {
    FakeSubsonicApi api;
    MemCache cache;
    TasteSync s{api, cache, fixed(T0)};
    s.record([](const TasteState& st) {
        return st.skipped("a", T0).skipped("a", T0).banned("z", T0, true).skipped("once", T0);
    });
    s.flush();
    REQUIRE(api.playlists.size() == 1);
    const auto& pl = api.playlists.begin()->second;
    CHECK(pl.playlist.name == BURIED_PLAYLIST);
    CHECK(ids(pl) == std::set<std::string>{"a", "z"});
}

TEST_CASE("removed_from_playlist_resets_song") {
    FakeSubsonicApi api;
    MemCache cache;
    {
        TasteSync s{api, cache, fixed(T0)};
        s.record([](const TasteState& st) { return st.skipped("s1", T0).skipped("s1", T0); });
        s.flush();
    }
    api.playlists.begin()->second.songs.clear();
    TasteSync fresh{api, cache, fixed(T0)};
    CHECK_FALSE(fresh.state().entries().contains("s1"));
}

TEST_CASE("garbled_comment_starts_empty") {
    FakeSubsonicApi api;
    addPlaylist(api, "p", {}, "not json");
    MemCache cache;
    TasteSync s{api, cache, fixed(T0)};
    CHECK(s.state().entries().empty());
}

TEST_CASE("push_writes_compacted_json_and_syncs_playlist_members") {
    FakeSubsonicApi api;
    MemCache cache;
    const auto now = T0 + 400 * DAY;
    TasteSync s{api, cache, fixed(now)};
    s.record([now](const TasteState&) {
        return TasteState{{{"old", entry(1.0, 0, T0)}}}.skipped("b", now).skipped("b", now);
    });
    s.flush();
    const auto& pl = api.playlists.begin()->second;
    REQUIRE(pl.songs.size() == 1);
    CHECK(pl.songs[0].id == "b");
    const auto back = decodeWire(pl.playlist.comment);
    CHECK(back.entries().size() == 1);
    CHECK(back.entries().contains("b"));
}

TEST_CASE("offline_pull_fails_uses_cache") {
    FakeSubsonicApi api;
    api.failing = true;
    const auto cached = TasteState{}.skipped("x", T0).skipped("x", T0);
    MemCache cache{TasteSnapshot{cached.entries(), {"x"}, 0}};
    TasteSync s{api, cache, fixed(T0)};
    CHECK(s.state().buried(T0) == std::unordered_set<std::string>{"x"});
}

TEST_CASE("pull_failure_backs_off_instead_of_retrying_every_call") {
    FakeSubsonicApi api;
    api.failing = true;
    MemCache cache;
    TasteSync s{api, cache, fixed(T0)};
    s.state();
    s.state();
    s.state();
    CHECK(std::ranges::count(api.calls, "getPlaylists") == 1);
}

TEST_CASE("garbled_comment_keeps_other_devices_songs_in_playlist") {
    FakeSubsonicApi api;
    addPlaylist(api, "p", {"y", "z"}, "not json");
    MemCache cache;
    TasteSync s{api, cache, fixed(T0)};
    s.record([](const TasteState& st) { return st.skipped("a", T0).skipped("a", T0); });
    s.flush();
    CHECK(ids(api.playlists.at("p")) == std::set<std::string>{"a", "y", "z"});
}

TEST_CASE("removal_keeps_newer_local_entry") {
    FakeSubsonicApi api;
    addPlaylist(api, "p", {}, std::nullopt);
    const auto newer = TasteState{}.skipped("y", T0 + 10).skipped("y", T0 + 10);
    MemCache cache{TasteSnapshot{newer.entries(), {"y"}, T0}};
    TasteSync s{api, cache, fixed(T0 + 20)};
    CHECK(s.state().entries().contains("y"));
}

TEST_CASE("decayed_out_of_playlist_is_not_a_removal") {
    FakeSubsonicApi api;
    addPlaylist(api, "p", {}, std::nullopt);
    const TasteState faded{{{"y", entry(1.4, 0, T0)}}};
    MemCache cache{TasteSnapshot{faded.entries(), {"y"}, T0}};
    TasteSync s{api, cache, fixed(T0 + 5)};
    CHECK(s.state().entries().contains("y"));
}
