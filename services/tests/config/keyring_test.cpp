// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>
#include <filesystem>
#include <fstream>

#include "apollo/services/config/atomic_file.hpp"
#include "apollo/services/config/keyring.hpp"

using namespace apollo::services;
namespace fs = std::filesystem;

namespace {

/// Stands in for secret-tool: logs its arguments to `calls`, keeps one secret in `secret`.
constexpr const char* FAKE_SECRET_TOOL = R"(#!/bin/sh
dir=$(dirname "$0")
echo "$*" >> "$dir/calls"
case "$1" in
  store) cat > "$dir/secret" ;;
  lookup) [ -f "$dir/secret" ] || exit 1; cat "$dir/secret"; echo ;;
  clear) rm -f "$dir/secret"; exit 3 ;;
esac
)";

fs::path fakeTool(const QTemporaryDir& tmp) {
    const fs::path script = fs::path(tmp.path().toStdString()) / "secret-tool";
    std::ofstream(script) << FAKE_SECRET_TOOL;
    fs::permissions(script, fs::perms::owner_all);
    return script;
}

}  // namespace

TEST_CASE("store, lookup and clear pass the the old app attributes", "[keyring]") {
    QTemporaryDir tmp;
    const auto script = fakeTool(tmp);
    const Keyring keyring(script.string());

    REQUIRE_FALSE(keyring.get("Yuru"));
    REQUIRE(keyring.set("Yuru", "pa ss\nword"));
    REQUIRE(keyring.get("Yuru") == "pa ss\nword");
    REQUIRE(keyring.set(Keyring::musicBrainzKey("mb"), "x", "Apollo (MusicBrainz)"));
    REQUIRE(keyring.clear(std::string{Keyring::LISTENBRAINZ_KEY}));  // exit 3 still counts, as the old app

    REQUIRE(readTextFile(script.parent_path() / "calls") ==
            "lookup service apollo user Yuru\n"
            "store --label=Apollo (Navidrome) service apollo user Yuru\n"
            "lookup service apollo user Yuru\n"
            "store --label=Apollo (MusicBrainz) service apollo user musicbrainz:mb\n"
            "clear service apollo user listenbrainz\n");
}

TEST_CASE("a missing secret-tool fails soft", "[keyring]") {
    const Keyring keyring("/nonexistent/secret-tool");
    REQUIRE_FALSE(keyring.get("Yuru"));
    REQUIRE_FALSE(keyring.set("Yuru", "pw"));
    REQUIRE_FALSE(keyring.clear("Yuru"));
}

TEST_CASE("rating-sync keys", "[keyring]") {
    REQUIRE(Keyring::musicBrainzKey("yuru") == "musicbrainz:yuru");
    REQUIRE(Keyring::LISTENBRAINZ_KEY == "listenbrainz");
}
