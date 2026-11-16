// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "apollo/services/art/art_match.hpp"

using namespace apollo::services;

namespace {

std::string fixture(const std::string& path) {
    std::ifstream in(std::string(APOLLO_TEST_DATA_DIR) + "/" + path, std::ios::binary);
    REQUIRE(in);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

std::string itunesBody(const std::vector<std::pair<std::string, std::string>>& albums) {
    std::string out = "{\"results\":[";
    for (std::size_t i = 0; i < albums.size(); ++i) {
        const auto& [title, artist] = albums[i];
        if (i > 0) out += ",";
        out += "{\"collectionName\":\"" + title + "\",\"artistName\":\"" + artist +
               "\",\"artworkUrl100\":\"https://a/" + std::to_string(title.size()) + "/100x100bb.jpg\"}";
    }
    return out + "]}";
}

}  // namespace

TEST_CASE("iTunes exact album and artist gives large artwork", "[art_match]") {
    auto url = art_match::itunes(fixture("itunes/alleyez.json"), "All Eyez On Me", {"2Pac"});
    REQUIRE(url);
    REQUIRE(url->ends_with("1500x1500bb.jpg"));
}

TEST_CASE("iTunes never picks a wrong album or a single", "[art_match]") {
    REQUIRE_FALSE(art_match::itunes(fixture("itunes/colour.json"), "The Colour and the Shape", {"Foo Fighters"}));
}

TEST_CASE("MusicBrainz release group gives a Cover Art Archive URL", "[art_match]") {
    auto urls = art_match::releaseGroups(fixture("mb/rg_colour.json"), "The Colour and the Shape");
    REQUIRE_FALSE(urls.empty());
    REQUIRE(urls.front().starts_with("https://coverartarchive.org/release-group/"));
    REQUIRE(urls.front().ends_with("/front-1200"));
}

TEST_CASE("normalisation ignores editions and punctuation", "[art_match]") {
    REQUIRE(art_match::norm("Bully (Deluxe)") == art_match::norm("Bully"));
    REQUIRE(art_match::norm("The Beatles (White Album) [Super Deluxe]") == art_match::norm("The Beatles"));
    REQUIRE(art_match::norm("Rock & Roll") == art_match::norm("rock and roll"));
}

TEST_CASE("search title drops year prefix and edition notes", "[art_match]") {
    REQUIRE(art_match::titles("1991. Metallica") == std::vector<std::string>{"Metallica"});
    REQUIRE(art_match::titles("Songs In The Key Of Life (2011 SHM-SACD)") ==
            std::vector<std::string>{"Songs In The Key Of Life"});
    REQUIRE(art_match::titles("we fell in love in october / October Passed Me By") ==
            std::vector<std::string>{"we fell in love in october / October Passed Me By", "we fell in love in october",
                                     "October Passed Me By"});
}

TEST_CASE("iTunes single or EP accepted when no album matches", "[art_match]") {
    auto body = itunesBody({{"Donda (Deluxe)", "Kanye West"}, {"BULLY - EP", "Ye"}});
    REQUIRE(art_match::itunes(body, "Bully (Deluxe)", {"Ye"}) == "https://a/10/1500x1500bb.jpg");
}

TEST_CASE("iTunes prefers the album over a single of the same name", "[art_match]") {
    auto body = itunesBody({{"Blue - Single", "Joni Mitchell"}, {"Blue", "Joni Mitchell"}});
    REQUIRE(art_match::itunes(body, "Blue", {"Joni Mitchell"}) == "https://a/4/1500x1500bb.jpg");
}

TEST_CASE("iTunes matches split titles and artist-prefixed titles", "[art_match]") {
    REQUIRE(art_match::itunes(itunesBody({{"October Passed Me By - Single", "girl in red"}}),
                              "we fell in love in october / October Passed Me By", {"girl in red"}));
    REQUIRE(art_match::itunes(itunesBody({{"Led Zeppelin IV (Remastered)", "Led Zeppelin"}}), "IV", {"Led Zeppelin"}));
    REQUIRE(art_match::itunes(itunesBody({{"Metallica (Remastered)", "Metallica"}}), "1991. Metallica", {"Metallica"}));
}

TEST_CASE("artists splits joined names", "[art_match]") {
    REQUIRE(art_match::artists("MF DOOM • MF Doom") == std::vector<std::string>{"MF DOOM", "MF Doom"});
    REQUIRE(art_match::artists("Kanye West; Lil Wayne") == std::vector<std::string>{"Kanye West", "Lil Wayne"});
}

TEST_CASE("release groups lists every candidate best first", "[art_match]") {
    std::string body =
        R"({"release-groups":[{"id":"b","title":"White Pony","score":95},{"id":"a","title":"White Pony","score":100},{"id":"c","title":"Black Pony","score":100}]})";
    REQUIRE(art_match::releaseGroups(body, "White Pony") ==
            std::vector<std::string>{"https://coverartarchive.org/release-group/a/front-1200",
                                     "https://coverartarchive.org/release-group/b/front-1200"});
}

TEST_CASE("junk bodies match nothing", "[art_match]") {
    REQUIRE_FALSE(art_match::itunes("not json", "Blue", {"Joni Mitchell"}));
    REQUIRE(art_match::releaseGroups(R"({"release-groups":"nope"})", "Blue").empty());
}

TEST_CASE("iTunes result with no artist name matches nobody", "[art_match]") {
    REQUIRE_FALSE(art_match::itunes(itunesBody({{"Blue", ""}}), "Blue", {"Joni Mitchell"}));
    REQUIRE_FALSE(art_match::itunes(R"({"results":[{"collectionName":"Blue","artworkUrl100":"https://a/100x100bb.jpg"}]})",
                                    "Blue", {"Joni Mitchell"}));
    REQUIRE(art_match::itunes(itunesBody({{"Blue", ""}, {"Blue", "Joni Mitchell"}}), "Blue", {"Joni Mitchell"}));
}

TEST_CASE("very long server strings are handled", "[art_match]") {
    const std::string longTitle = "(" + std::string(200'000, 'x');
    REQUIRE(art_match::norm(longTitle).size() <= 512);
    REQUIRE_FALSE(art_match::titles(longTitle).empty());
    REQUIRE_FALSE(art_match::itunes(itunesBody({{longTitle, longTitle}}), "Blue", {"Joni Mitchell"}));
}
