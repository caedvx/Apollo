// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <variant>

#include <QTemporaryDir>
#include <nlohmann/json.hpp>

#include "apollo/error.hpp"
#include "apollo/services/lyrics/file_lyrics_store.hpp"
#include "apollo/services/lyrics/text_file.hpp"
#include "lyrics_test_support.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace apollo::test;
namespace fs = std::filesystem;

namespace {

// A store over a temp dir holding one data file as `<id>.json`.
struct StoreWith {
    QTemporaryDir tmp;
    FileLyricsStore store{pathOf(tmp)};
    explicit StoreWith(const std::string& dataName, const std::string& id = "s1") {
        fs::copy_file(dataFile(dataName), pathOf(tmp) / (id + ".json"));
    }
};

std::optional<LyricsStore::Found> found(const std::optional<LyricsStore::Entry>& entry) {
    if (!entry) return std::nullopt;
    if (const auto hit = std::get_if<LyricsStore::Found>(&*entry)) return *hit;
    return std::nullopt;
}

}  // namespace

TEST_CASE("missing file is a miss", "[lyrics][store]") {
    QTemporaryDir tmp;
    FileLyricsStore store(pathOf(tmp) / "never-made");
    REQUIRE_FALSE(store.get("s1").has_value());
}

TEST_CASE("wrapped file unwraps lyrics and final", "[lyrics][store]") {
    StoreWith with("wrapped.json");
    const auto hit = found(with.store.get("s1"));
    REQUIRE(hit);
    REQUIRE(hit->final);
    REQUIRE(hit->lyrics.synced);
    REQUIRE(hit->lyrics.lines.size() == 3);
    REQUIRE(hit->lyrics.lines[0] == LyricLine{19950, "First line", std::nullopt});
    REQUIRE(hit->lyrics.lines[2].text.empty());

    StoreWith unsynced("wrapped-unsynced.json");
    const auto plain = found(unsynced.store.get("s1"));
    REQUIRE(plain);
    REQUIRE_FALSE(plain->final);
    REQUIRE(plain->lyrics.lines[0] == LyricLine{std::nullopt, "Plain words", std::nullopt});
}

TEST_CASE("bare lyrics from an earlier version: final only when synced", "[lyrics][store]") {
    StoreWith synced("legacy-synced.json");
    const auto a = found(synced.store.get("s1"));
    REQUIRE(a);
    REQUIRE(a->final);
    REQUIRE(a->lyrics.lines[0].text == "Old synced");

    StoreWith unsynced("legacy-unsynced.json");
    const auto b = found(unsynced.store.get("s1"));
    REQUIRE(b);
    REQUIRE_FALSE(b->final);
}

TEST_CASE("not-found-v2 is NotFound", "[lyrics][store]") {
    StoreWith with("not-found.json");
    auto entry = with.store.get("s1");
    REQUIRE(entry.has_value());
    REQUIRE(std::holds_alternative<LyricsStore::NotFound>(*entry));
}

TEST_CASE("bad files are a miss, never an exception", "[lyrics][store]") {
    for (const char* name : {"old-not-found.json", "truncated.json", "wrong-type.json", "no-final.json"}) {
        INFO(name);
        StoreWith with(name);
        REQUIRE_NOTHROW(with.store.get("s1"));
        REQUIRE_FALSE(with.store.get("s1").has_value());
    }
}

TEST_CASE("round trip keeps lyrics, final and misses", "[lyrics][store]") {
    QTemporaryDir tmp;
    const fs::path dir = pathOf(tmp) / "lyrics";
    FileLyricsStore store(dir);
    const Lyrics synced = wordLyrics("héllo 夜");
    const Lyrics plain{false, {LyricLine{std::nullopt, "plain", std::nullopt}}};

    store.put(song("a"), LyricsStore::Found{synced});
    store.put(song("b"), LyricsStore::Found{plain, false});
    store.put(song("c"), LyricsStore::NotFound{});

    const auto a = found(store.get("a"));
    REQUIRE(a);
    REQUIRE(a->lyrics == synced);
    REQUIRE(a->final);
    const auto b = found(store.get("b"));
    REQUIRE(b);
    REQUIRE(b->lyrics == plain);
    REQUIRE_FALSE(b->final);
    REQUIRE(std::holds_alternative<LyricsStore::NotFound>(*store.get("c")));

    // the old app-readable: the wrapped shape, and the exact miss marker.
    auto json = nlohmann::json::parse(*readTextFile(dir / "a.json"));
    REQUIRE(json.at("final") == true);
    REQUIRE(json.at("lyrics").at("synced") == true);
    REQUIRE(json.at("lyrics").at("lines")[0].at("startMs") == 0);
    REQUIRE(*readTextFile(dir / "c.json") == "not-found-v2");
    REQUIRE_FALSE(fs::exists(dir / "a.json.tmp"));

    store.put(song("c"), LyricsStore::Found{plain, true});
    REQUIRE(found(store.get("c")));
}

TEST_CASE("unwritable store throws ApiError", "[lyrics][store]") {
    QTemporaryDir tmp;
    const fs::path blocker = pathOf(tmp) / "file";
    writeTextFileAtomically(blocker, "x");
    FileLyricsStore store(blocker);
    REQUIRE_THROWS_AS(store.put(song("a"), LyricsStore::NotFound{}), ApiError);
}
