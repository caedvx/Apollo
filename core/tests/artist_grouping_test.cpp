// SPDX-License-Identifier: AGPL-3.0-or-later
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "apollo/artists/artist_grouping.hpp"

using apollo::Artist;
using apollo::Candidate;
using apollo::artist_grouping::group;
using apollo::artist_grouping::parseMusicBrainzSearch;
using Ids = std::vector<std::string>;
using Candidates = std::unordered_map<std::string, std::vector<Candidate>>;

namespace {

Artist artist(std::string id, std::string name, int albums, std::optional<std::string> mbid = std::nullopt) {
    Artist a;
    a.id = std::move(id);
    a.name = std::move(name);
    a.albumCount = albums;
    a.musicBrainzId = std::move(mbid);
    return a;
}

const Artist kanye = artist("k", "Kanye West", 9);
const Artist ye = artist("y", "Ye", 1);
const Artist doom = artist("d", "MF Doom", 1, "doom-mbid");
const Artist madvillain = artist("m", "Madvillain", 1);

}  // namespace

TEST_CASE("same identity merges under the name with most albums") {
    Candidates candidates{
        {"Kanye West", {{"ye-mbid", 100}, {"ty", 89}}},
        {"Ye", {{"ye-mbid", 100}, {"glutamato", 89}}},
        {"Madvillain", {{"madvillain-mbid", 100}}},
    };
    auto aliases = group({kanye, ye, doom, madvillain}, candidates);
    CHECK(aliases.members("y") == Ids{"k", "y"});
    CHECK(aliases.name("y") == "Kanye West");
    CHECK(aliases.primary("y") == "k");
    CHECK(aliases.members("d") == Ids{"d"});
    CHECK(aliases.members("m") == Ids{"m"});
}

TEST_CASE("ambiguous name prefers an identity already in the library") {
    Candidates candidates{
        {"Kanye West", {{"ye-mbid", 100}}},
        {"Ye", {{"someone-else", 100}, {"ye-mbid", 97}}},
    };
    auto aliases = group({kanye, ye}, candidates);
    CHECK(aliases.members("k") == Ids{"k", "y"});
}

TEST_CASE("weak matches stay apart") {
    Candidates candidates{
        {"Kanye West", {{"ye-mbid", 100}}},
        {"Ye", {{"ye-mbid", 80}}},
    };
    auto aliases = group({kanye, ye}, candidates);
    CHECK(aliases.members("y") == Ids{"y"});
    CHECK(aliases.byName().count("nobody") == 0);
}

TEST_CASE("names and byName map every id to its primary") {
    Candidates candidates{
        {"Kanye West", {{"ye-mbid", 100}}},
        {"Ye", {{"ye-mbid", 100}}},
    };
    auto aliases = group({kanye, ye}, candidates);
    auto names = aliases.names();
    CHECK(names.at("k") == "Kanye West");
    CHECK(names.at("y") == "Kanye West");
    CHECK(aliases.byName().at("Kanye West") == "k");
    CHECK(apollo::ArtistAliases::empty().names().empty());
    CHECK(apollo::ArtistAliases::empty().primary("x") == "x");
    CHECK_FALSE(apollo::ArtistAliases::empty().name("x").has_value());
}

TEST_CASE("parses MusicBrainz search") {
    auto body = R"({"artists":[{"id":"164f","name":"Ye","score":100},{"id":"3fc6","name":"Glutamato Ye-Ye","score":89}]})";
    auto parsed = parseMusicBrainzSearch(body);
    REQUIRE(parsed.size() == 2);
    CHECK(parsed[0] == Candidate{"164f", 100});
    CHECK(parsed[1] == Candidate{"3fc6", 89});
}

TEST_CASE("MusicBrainz parsing tolerates bad input") {
    CHECK(parseMusicBrainzSearch("not json").empty());
    CHECK(parseMusicBrainzSearch("{}").empty());
    auto parsed = parseMusicBrainzSearch(R"({"artists":[{"name":"x"},{"id":"a"}]})");
    REQUIRE(parsed.size() == 1);
    CHECK(parsed[0] == Candidate{"a", 0});
}
