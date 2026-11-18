// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>
#include <filesystem>
#include <fstream>

#include "apollo/services/config/atomic_file.hpp"
#include "apollo/services/config/config_store.hpp"

using namespace apollo::services;
namespace fs = std::filesystem;

namespace {

fs::path tempPath(const QTemporaryDir& dir) { return fs::path(dir.path().toStdString()); }

void write(const fs::path& file, const std::string& text) { std::ofstream(file) << text; }

}  // namespace

TEST_CASE("roundTrip_and_defaults", "[config]") {
    QTemporaryDir tmp;
    const auto dir = tempPath(tmp);
    const auto defaults = loadConfig(dir);
    REQUIRE(defaults.serverUrl == "http://localhost:4533");
    REQUIRE(defaults.user == "Yuru");
    REQUIRE(defaults.outputMode == OutputMode::Exclusive);
    auto changed = defaults;
    changed.outputMode = OutputMode::Shared;
    changed.eqBindings = {{"sink", "p1"}};
    saveConfig(dir, changed);
    REQUIRE(loadConfig(dir) == changed);
}

TEST_CASE("glassPrefs_roundTrip", "[config]") {
    QTemporaryDir tmp;
    const auto dir = tempPath(tmp);
    write(dir / "config.json", R"({"user": "Yuru"})");
    const auto old = loadConfig(dir);
    REQUIRE(old.glassStyle == "Balanced");
    REQUIRE_FALSE(old.reduceMotion);
    auto changed = old;
    changed.glassStyle = "Liquid";
    changed.reduceMotion = true;
    saveConfig(dir, changed);
    REQUIRE(loadConfig(dir) == changed);
}

TEST_CASE("corruptFile_fallsBackToDefaults", "[config]") {
    QTemporaryDir tmp;
    const auto dir = tempPath(tmp);
    write(dir / "config.json", "{not json");
    REQUIRE(loadConfig(dir) == Config{});
}

TEST_CASE("unreadable config is kept as config.json.bad, first copy wins", "[config]") {
    QTemporaryDir tmp;
    const auto dir = tempPath(tmp);
    write(dir / "config.json", R"({"user": 42})");
    REQUIRE(loadConfig(dir) == Config{});
    REQUIRE(readTextFile(dir / "config.json.bad") == R"({"user": 42})");

    saveConfig(dir, Config{});
    write(dir / "config.json", "{second bad");
    REQUIRE(loadConfig(dir) == Config{});
    REQUIRE(readTextFile(dir / "config.json.bad") == R"({"user": 42})");
}

TEST_CASE("good or empty config leaves no .bad copy", "[config]") {
    QTemporaryDir tmp;
    const auto dir = tempPath(tmp);
    write(dir / "config.json", "");
    loadConfig(dir);
    saveConfig(dir, Config{});
    loadConfig(dir);
    REQUIRE_FALSE(fs::exists(dir / "config.json.bad"));
}

TEST_CASE("saved file has every key in a fixed, pretty-printed layout", "[config]") {
    Config config;
    config.eqDefaultProfileId = "p2";
    config.eqBindings = {{"sink", "p1"}};
    REQUIRE(configToJson(config) == R"({
    "serverUrl": "http://localhost:4533",
    "user": "Yuru",
    "outputMode": "EXCLUSIVE",
    "exclusiveDevice": "hw:CARD=USB,DEV=0",
    "continuousPlay": true,
    "randomFallback": true,
    "keepPlayed": 5,
    "volume": 100,
    "eqEnabled": false,
    "eqDefaultProfileId": "p2",
    "eqAutoPreamp": true,
    "eqBindings": {
        "sink": "p1"
    },
    "glassStyle": "Balanced",
    "reduceMotion": false,
    "shell": "TopBar",
    "nowPlaying": "Card",
    "musicBrainzUser": "",
    "musicBrainzOn": true,
    "listenBrainzOn": true,
    "wordLyricsUrl": ""
})");
    const auto defaults = configToJson(Config{});
    REQUIRE(defaults.find(R"("eqDefaultProfileId": null,)") != std::string::npos);
    REQUIRE(defaults.find(R"("eqBindings": {},)") != std::string::npos);
}

TEST_CASE("a hand-written file loads, unknown keys ignored", "[config]") {
    QTemporaryDir tmp;
    const auto dir = tempPath(tmp);
    write(dir / "config.json", R"({
    "serverUrl": "http://nas:4533",
    "user": "Someone",
    "outputMode": "SHARED",
    "eqEnabled": true,
    "eqDefaultProfileId": null,
    "eqBindings": {"alsa_output.usb": "p9"},
    "nowPlaying": "Spread",
    "keepPlayed": 8,
    "futureKey": [1, 2, 3]
})");
    const auto config = loadConfig(dir);
    REQUIRE(config.serverUrl == "http://nas:4533");
    REQUIRE(config.user == "Someone");
    REQUIRE(config.outputMode == OutputMode::Shared);
    REQUIRE(config.eqEnabled);
    REQUIRE_FALSE(config.eqDefaultProfileId);
    REQUIRE(config.eqBindings == std::map<std::string, std::string>{{"alsa_output.usb", "p9"}});
    REQUIRE(config.nowPlaying == "Spread");
    REQUIRE(config.keepPlayed == 8);
    REQUIRE(config.volume == 100);
}

TEST_CASE("wrong types or unknown enum names fall back to defaults", "[config]") {
    QTemporaryDir tmp;
    const auto dir = tempPath(tmp);
    for (const auto* text : {R"({"outputMode": "LOUD", "user": "x"})", R"({"volume": "100", "user": "x"})",
                             R"({"user": null})", R"({"keepPlayed": 2.5, "user": "x"})", "[]"}) {
        write(dir / "config.json", text);
        REQUIRE(loadConfig(dir) == Config{});
    }
}

TEST_CASE("save is atomic and creates the dir", "[config]") {
    QTemporaryDir tmp;
    const auto dir = tempPath(tmp) / "nested" / "apollo";
    saveConfig(dir, Config{});
    REQUIRE(fs::exists(dir / "config.json"));
    REQUIRE_FALSE(fs::exists(dir / "config.json.tmp"));
    REQUIRE(readTextFile(dir / "config.json") == configToJson(Config{}));
}
