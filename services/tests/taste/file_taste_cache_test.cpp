// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>
#include <filesystem>
#include <fstream>

#include "apollo/services/taste/file_taste_cache.hpp"

using namespace apollo;
using namespace apollo::services;
namespace fs = std::filesystem;

TEST_CASE("snapshot round-trips through the file", "[file_taste_cache]") {
    QTemporaryDir tmp;
    const auto file = fs::path(tmp.path().toStdString()) / "cache" / "taste.json";
    FileTasteCache cache(file);
    REQUIRE_FALSE(cache.load());

    TasteSnapshot snapshot;
    snapshot.entries["s1"] = TasteEntry{.skip = 2.0, .play = 1.0, .updatedMs = 1234, .artistId = "a1", .banned = true};
    snapshot.members = {"s1", "s9"};
    snapshot.membersAtMs = 999;
    cache.save(snapshot);

    REQUIRE(fs::exists(file));
    REQUIRE_FALSE(fs::exists(file.string() + ".tmp"));
    const auto loaded = FileTasteCache(file).load();
    REQUIRE(loaded);
    REQUIRE(loaded->members == snapshot.members);
    REQUIRE(loaded->membersAtMs == 999);
    REQUIRE(loaded->entries.at("s1").skip == 2.0);
    REQUIRE(loaded->entries.at("s1").artistId == "a1");
    REQUIRE(loaded->entries.at("s1").banned);
}

TEST_CASE("a bad file loads as nothing", "[file_taste_cache]") {
    QTemporaryDir tmp;
    const auto file = fs::path(tmp.path().toStdString()) / "taste.json";
    std::ofstream(file) << "{not json";
    REQUIRE_FALSE(FileTasteCache(file).load());
}

TEST_CASE("a failed save is swallowed", "[file_taste_cache]") {
    QTemporaryDir tmp;
    const auto blocker = fs::path(tmp.path().toStdString()) / "file";
    std::ofstream(blocker) << "x";
    FileTasteCache cache(blocker / "taste.json");  // parent is a file, so the write fails
    REQUIRE_NOTHROW(cache.save(TasteSnapshot{}));
}
