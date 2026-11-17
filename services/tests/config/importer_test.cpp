// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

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

/// The import-backup-* dirs directly inside `dir`.
std::vector<fs::path> backups(const fs::path& dir) {
    std::vector<fs::path> found;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (entry.path().filename().string().starts_with("import-backup-")) found.push_back(entry.path());
    }
    return found;
}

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
    REQUIRE(summary.starts_with(
        "Imported config.json, eq (2 files), taste.json, artists.json, covers (1 file), lyrics (1 file), "
        "word-lyrics (1 file); replaced 1 file, old copies in import-backup-"));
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

TEST_CASE("every replaced file is backed up first, keeping its layout", "[importer]") {
    QTemporaryDir tmp;
    const fs::path root = tmp.path().toStdString();
    const auto from = under(root / "apollo");
    const auto to = under(root / "apollo");
    write(from.config / "config.json", "legacy config");
    write(from.config / "eq" / "p1.json", "legacy p1");
    write(from.cache / "taste.json", "legacy taste");
    write(from.cache / "lyrics" / "deep" / "s1.lrc", "legacy lrc");
    write(to.config / "config.json", "cpp config");
    write(to.config / "eq" / "p1.json", "cpp p1");
    write(to.config / "eq" / "own.json", "cpp own");
    write(to.cache / "taste.json", "cpp taste");
    write(to.cache / "lyrics" / "deep" / "s1.lrc", "cpp lrc");

    const auto summary = importLegacy(from, to);
    REQUIRE(summary.find("; replaced 4 files, old copies in import-backup-") != std::string::npos);

    const auto configBackups = backups(to.config);
    const auto cacheBackups = backups(to.cache);
    REQUIRE(configBackups.size() == 1);
    REQUIRE(cacheBackups.size() == 1);
    REQUIRE(configBackups[0].filename() == cacheBackups[0].filename());
    REQUIRE(summary.ends_with(configBackups[0].filename().string()));
    REQUIRE(configBackups[0].filename().string().size() == std::string("import-backup-yyyyMMdd-HHmmss").size());

    REQUIRE(readTextFile(configBackups[0] / "config.json") == "cpp config");
    REQUIRE(readTextFile(configBackups[0] / "eq" / "p1.json") == "cpp p1");
    REQUIRE_FALSE(fs::exists(configBackups[0] / "eq" / "own.json"));
    REQUIRE(readTextFile(cacheBackups[0] / "taste.json") == "cpp taste");
    REQUIRE(readTextFile(cacheBackups[0] / "lyrics" / "deep" / "s1.lrc") == "cpp lrc");

    REQUIRE(readTextFile(to.config / "config.json") == "legacy config");
    REQUIRE(readTextFile(to.config / "eq" / "p1.json") == "legacy p1");
    REQUIRE(readTextFile(to.config / "eq" / "own.json") == "cpp own");
    REQUIRE(readTextFile(to.cache / "lyrics" / "deep" / "s1.lrc") == "legacy lrc");

    importLegacy(from, to);  // a second import in the same second gets its own backup dir
    REQUIRE(backups(to.config).size() == 2);
    REQUIRE(readTextFile(configBackups[0] / "config.json") == "cpp config");
}

TEST_CASE("a fresh target gets no backup dir", "[importer]") {
    QTemporaryDir tmp;
    const fs::path root = tmp.path().toStdString();
    const auto from = under(root / "apollo");
    const auto to = under(root / "apollo");
    write(from.config / "config.json", "legacy config");
    REQUIRE(importLegacy(from, to) == "Imported config.json");
    REQUIRE(backups(to.config).empty());
}

TEST_CASE("importing into the same folders does nothing", "[importer]") {
    QTemporaryDir tmp;
    const fs::path root(tmp.path().toStdString());
    const DataDirs same{root / "config", root / "cache"};
    fs::create_directories(same.config);
    writeFileAtomically(same.config / "config.json", "{}");
    REQUIRE(importLegacy(same, same) == "Nothing to import");
    REQUIRE(readTextFile(same.config / "config.json") == "{}");
    REQUIRE_FALSE(fs::exists(same.config / "import-backup"));
}
