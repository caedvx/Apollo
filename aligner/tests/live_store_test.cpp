// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>

#include "apollo/aligner/record_json.hpp"
#include "apollo/services/config/atomic_file.hpp"

using namespace apollo::aligner;
namespace fs = std::filesystem;

// Hidden ("[.live]"): run with APOLLO_ALIGNER_STORE=<a copy of ~/.local/share/apollo/word-lyrics> to check that
// every real record reads and writes back byte for byte.
TEST_CASE("every record in a real store round-trips", "[.live][aligner]") {
    const char* dir = std::getenv("APOLLO_ALIGNER_STORE");
    if (!dir) SKIP("APOLLO_ALIGNER_STORE not set");
    int checked = 0;
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.path().extension() != ".json") continue;
        const auto text = apollo::services::readTextFile(entry.path());
        REQUIRE(text);
        INFO(entry.path().filename().string());
        const auto record = parseRecord(*text);
        REQUIRE(record);
        REQUIRE(recordJson(*record, Defaults::Omit) == *text);
        ++checked;
    }
    WARN("records checked: " << checked);
    REQUIRE(checked > 0);
}
