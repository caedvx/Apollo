// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>
#include <filesystem>
#include <fstream>

#include "apollo/services/config/atomic_file.hpp"
#include "apollo/services/config/importer.hpp"

using namespace apollo::services;
namespace fs = std::filesystem;

namespace {

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file) << text;
}

DataDirs under(const fs::path& root) { return {root / "config", root / "cache"}; }

}  // namespace

TEST_CASE("imports every legacy item, overwriting", "[importer]") {
    QTemporaryDir tmp;
    const fs::path root = tmp.path().toStdString();
    const auto from = under(root / "apollo");
    const auto to = under(root / "apollo");
    write(from.config / "config.json", R"({"user": "old"})");
    write(from.config / "eq" / "p1.json", "1");
    write(from.config / "eq" / "p2.json", "2");
    write(from.config / "aligner.json", "not ours");
    write(from.cache / "taste.json", "taste");
    write(from.cache / "artists.json", "artists");
    write(from.cache / "covers" / "a.jpg", "jpg");
    write(from.cache / "lyrics" / "s1.lrc", "lrc");
    write(from.cache / "word-lyrics" / "deep" / "s1.json", "words");
    write(to.config / "config.json", R"({"user": "new"})");
    write(to.cache / "covers" / "kept.jpg", "kept");

    REQUIRE(isFirstLaunch(under(root / "nowhere")));
    REQUIRE_FALSE(isFirstLaunch(to));

    const auto summary = importLegacy(from, to);
    REQUIRE(summary ==
            "Imported config.json, eq (2 files), taste.json, artists.json, covers (1 file), lyrics (1 file), "
            "word-lyrics (1 file)");
    REQUIRE(readTextFile(to.config / "config.json") == R"({"user": "old"})");
    REQUIRE(readTextFile(to.config / "eq" / "p2.json") == "2");
    REQUIRE_FALSE(fs::exists(to.config / "aligner.json"));
    REQUIRE(readTextFile(to.cache / "taste.json") == "taste");
    REQUIRE(readTextFile(to.cache / "artists.json") == "artists");
    REQUIRE(readTextFile(to.cache / "covers" / "a.jpg") == "jpg");
    REQUIRE(readTextFile(to.cache / "covers" / "kept.jpg") == "kept");
    REQUIRE(readTextFile(to.cache / "word-lyrics" / "deep" / "s1.json") == "words");
    REQUIRE_FALSE(fs::exists(to.config / "config.json.tmp"));
}

TEST_CASE("missing items are skipped", "[importer]") {
    QTemporaryDir tmp;
    const fs::path root = tmp.path().toStdString();
    const auto from = under(root / "apollo");
    const auto to = under(root / "apollo");
    REQUIRE(importLegacy(from, to) == "Nothing to import");
    write(from.cache / "taste.json", "taste");
    REQUIRE(importLegacy(from, to) == "Imported taste.json");
}
