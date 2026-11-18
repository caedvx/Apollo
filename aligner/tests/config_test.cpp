// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include "aligner_test_support.hpp"
#include "apollo/aligner/config.hpp"

using namespace apollo;
using namespace apollo::aligner;
using namespace apollo::test;

namespace {

struct ConfigFile {
    QTemporaryDir tmp;
    std::filesystem::path path = pathOf(tmp) / "aligner.json";
    AlignerConfig load(const std::string& text) {
        services::writeFileAtomically(path, text);
        return loadConfig(path);
    }
};

}  // namespace

TEST_CASE("config reads every field and ignores unknown ones", "[aligner][config]") {
    ConfigFile file;
    REQUIRE(file.load(R"({ "serverUrl": "http://nas:4533", "user": "Yuru", "port": 5000, "models": "/m", "extra": 1 })") ==
            AlignerConfig{"http://nas:4533", "Yuru", 5000, "/m"});
}

TEST_CASE("config defaults the server, port and models", "[aligner][config]") {
    ConfigFile file;
    const AlignerConfig config = file.load(R"({ "user": "Yuru" })");
    REQUIRE(config.serverUrl == "http://localhost:4533");
    REQUIRE(config.port == 4534);
    REQUIRE(config.models.empty());
}

TEST_CASE("config rejects missing and bad files", "[aligner][config]") {
    ConfigFile file;
    REQUIRE_THROWS_AS(loadConfig(pathOf(file.tmp) / "none.json"), ConfigError);
    REQUIRE_THROWS_AS(file.load(R"({ "port": 4534 })"), ConfigError);
    REQUIRE_THROWS_AS(file.load(R"({ "user": " " })"), ConfigError);
    REQUIRE_THROWS_AS(file.load(R"({ "user": "u", "port": 0 })"), ConfigError);
    REQUIRE_THROWS_AS(file.load(R"({ "user": "u", "models": 3 })"), ConfigError);
    REQUIRE_THROWS_AS(file.load("not json"), ConfigError);
}
