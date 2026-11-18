// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <string>

#include "apollo/eq/eq_json.hpp"

using namespace apollo;

namespace {

// The exact stored format (4-space pretty print, defaults left out, no trailing newline).
const std::string BOTH_EARS = R"({
    "id": "b113693c-b542-4416-9e5a-00eb7c6538f3",
    "name": "Wan'er SG2 Lion",
    "left": {
        "preampDb": -7.1,
        "filters": [
            {
                "type": "PEAK",
                "fc": 83.0,
                "gainDb": 1.4,
                "q": 1.4
            },
            {
                "type": "LOW_SHELF",
                "fc": 105.0,
                "gainDb": -2.4,
                "q": 0.7
            },
            {
                "type": "HIGH_SHELF",
                "fc": 10000.0,
                "gainDb": 6.7,
                "q": 2.0,
                "enabled": false
            }
        ]
    },
    "right": null
})";

const std::string PER_EAR = R"({
    "id": "0d3c1f4e-6a7b-4c2d-9e8f-123456789abc",
    "name": "Left \"bright\" é",
    "left": {
        "preampDb": 0.0,
        "filters": []
    },
    "right": {
        "preampDb": -0.5,
        "filters": [
            {
                "type": "PEAK",
                "fc": 1.0E7,
                "gainDb": 1.0E-5,
                "q": 0.30000000000000004
            }
        ]
    }
})";

}  // namespace

TEST_CASE("eq json round trips the stored format byte for byte", "[eq_json]") {
    for (const std::string& text : {BOTH_EARS, PER_EAR}) {
        auto p = profileFromJson(text);
        REQUIRE(p);
        REQUIRE(profileToJson(*p) == text);
    }
}

TEST_CASE("eq json reads fields and enum names", "[eq_json]") {
    auto p = profileFromJson(BOTH_EARS);
    REQUIRE(p);
    REQUIRE(p->id == "b113693c-b542-4416-9e5a-00eb7c6538f3");
    REQUIRE(p->name == "Wan'er SG2 Lion");
    REQUIRE_FALSE(p->perEar());
    REQUIRE(p->left.preampDb == -7.1);
    REQUIRE(p->left.filters.size() == 3);
    REQUIRE(p->left.filters[0].type == FilterType::Peak);
    REQUIRE(p->left.filters[0].enabled);
    REQUIRE(p->left.filters[1].type == FilterType::LowShelf);
    REQUIRE(p->left.filters[2].type == FilterType::HighShelf);
    REQUIRE_FALSE(p->left.filters[2].enabled);

    auto e = profileFromJson(PER_EAR);
    REQUIRE(e);
    REQUIRE(e->perEar());
    REQUIRE(e->left.filters.empty());
    REQUIRE(e->right->filters[0].fc == 1e7);
}

TEST_CASE("eq json ignores unknown keys and accepts integer numbers", "[eq_json]") {
    auto p = profileFromJson(
        R"({"id":"a","name":"n","extra":1,"left":{"preampDb":-2,"filters":[{"type":"PEAK","fc":1000,"gainDb":2,"q":1,"x":0}]},"right":null})");
    REQUIRE(p);
    REQUIRE(p->left.preampDb == -2.0);
    REQUIRE(p->left.filters[0].fc == 1000.0);
}

TEST_CASE("eq json rejects malformed or incomplete profiles", "[eq_json]") {
    REQUIRE_FALSE(profileFromJson(""));
    REQUIRE_FALSE(profileFromJson("not json"));
    REQUIRE_FALSE(profileFromJson("[]"));
    // right has no default, so it must be present.
    REQUIRE_FALSE(profileFromJson(R"({"id":"a","name":"n","left":{"preampDb":0,"filters":[]}})"));
    REQUIRE_FALSE(profileFromJson(R"({"id":"a","name":"n","left":null,"right":null})"));
    REQUIRE_FALSE(profileFromJson(
        R"({"id":"a","name":"n","left":{"preampDb":0,"filters":[{"type":"PK","fc":1,"gainDb":1,"q":1}]},"right":null})"));
    REQUIRE_FALSE(profileFromJson(
        R"({"id":"a","name":"n","left":{"preampDb":0,"filters":[{"type":"PEAK","fc":1,"gainDb":1}]},"right":null})"));
    REQUIRE_FALSE(profileFromJson(R"({"id":1,"name":"n","left":{"preampDb":0,"filters":[]},"right":null})"));
}

TEST_CASE("eq json rejects numbers too big for a double", "[eq_json]") {
    REQUIRE_FALSE(profileFromJson(R"({"id":"a","name":"n","left":{"preampDb":1e400,"filters":[]},"right":null})"));
    REQUIRE_FALSE(profileFromJson(
        R"({"id":"a","name":"n","left":{"preampDb":0,"filters":[{"type":"PEAK","fc":-1e400,"gainDb":1,"q":1}]},"right":null})"));
}

TEST_CASE("eq json escapes quotes, backslashes and control characters in names", "[eq_json]") {
    EqProfile p{"id", "a\\b\n\t\x01", EqChannel{1.5, {}}, std::nullopt};
    std::string text = profileToJson(p);
    REQUIRE(text.contains(R"("name": "a\\b\n\t\u0001",)"));
    REQUIRE(profileFromJson(text)->name == p.name);
}
