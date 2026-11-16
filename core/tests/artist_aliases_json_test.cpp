// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include "apollo/artists/artist_aliases_json.hpp"

using namespace apollo;

namespace {

// An excerpt of a real artists.json written by the old app, byte for byte.
constexpr std::string_view REAL = R"({
    "Led Zeppelin": [
        {
            "mbid": "678d88b2-87b0-403b-b63d-5da7465aecc3",
            "score": 100
        },
        {
            "mbid": "37463bf1-d77c-4702-b4db-642af32957a9",
            "score": 80
        }
    ],
    "JAŸ-Z": [
        {
            "mbid": "f82bcf78-5b69-4622-a5ef-73800768d9ac",
            "score": 100
        },
        {
            "mbid": "e1a54a6f-608f-461f-875e-3f55eb1d1144",
            "score": 53
        }
    ],
    "Alyona Alyona & Jerry Heil": [],
    "Gåte": [
        {
            "mbid": "7441014f-f8f5-494f-81db-ff166fbc078d",
            "score": 100
        }
    ]
})";

}  // namespace

TEST_CASE("artists.json from the old app reads and writes back byte for byte", "[artist_aliases_json]") {
    auto cache = artistCacheFromJson(REAL);
    REQUIRE(cache);
    REQUIRE(cache->size() == 4);
    REQUIRE((*cache)[0].first == "Led Zeppelin");
    REQUIRE((*cache)[0].second == std::vector<Candidate>{{"678d88b2-87b0-403b-b63d-5da7465aecc3", 100},
                                                         {"37463bf1-d77c-4702-b4db-642af32957a9", 80}});
    REQUIRE((*cache)[1].first == "JAŸ-Z");
    REQUIRE((*cache)[2].second.empty());
    REQUIRE(artistCacheToJson(*cache) == REAL);
}

TEST_CASE("an empty cache is an empty object", "[artist_aliases_json]") {
    REQUIRE(artistCacheToJson({}) == "{}");
    REQUIRE(artistCacheFromJson("{}") == ArtistCache{});
}

TEST_CASE("unknown keys are ignored", "[artist_aliases_json]") {
    auto cache = artistCacheFromJson(R"({"Ye":[{"mbid":"m","score":97,"name":"Ye"}]})");
    REQUIRE(cache == ArtistCache{{"Ye", {{"m", 97}}}});
}

TEST_CASE("malformed artists.json reads as nothing", "[artist_aliases_json]") {
    REQUIRE_FALSE(artistCacheFromJson("not json"));
    REQUIRE_FALSE(artistCacheFromJson("[]"));
    REQUIRE_FALSE(artistCacheFromJson(R"({"Ye":{}})"));
    REQUIRE_FALSE(artistCacheFromJson(R"({"Ye":[{"mbid":"m"}]})"));
    REQUIRE_FALSE(artistCacheFromJson(R"({"Ye":[{"score":1}]})"));
    REQUIRE_FALSE(artistCacheFromJson(R"({"Ye":[{"mbid":"m","score":"1"}]})"));
}

TEST_CASE("candidatesByName looks entries up by name", "[artist_aliases_json]") {
    auto byName = candidatesByName({{"Ye", {{"a", 99}}}, {"Kanye West", {}}});
    REQUIRE(byName.at("Ye") == std::vector<Candidate>{{"a", 99}});
    REQUIRE(byName.at("Kanye West").empty());
}
