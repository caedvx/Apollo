// SPDX-License-Identifier: AGPL-3.0-or-later
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "apollo/library/album_order.hpp"

using apollo::Album;
using apollo::album_order::chronologicalByArtist;
using apollo::album_order::topRatedChronological;
using Titles = std::vector<std::string>;
using Names = std::unordered_map<std::string, std::string>;

namespace {

Album album(const std::string& name, std::optional<std::string> artist, std::optional<int> year,
            std::optional<std::string> artistId = std::nullopt) {
    if (!artistId) artistId = artist;
    Album a;
    a.id = name;
    a.name = name;
    a.artist = std::move(artist);
    a.artistId = std::move(artistId);
    a.year = year;
    a.songCount = 1;
    return a;
}

Titles titles(const std::vector<Album>& albums) {
    Titles out;
    for (const auto& a : albums) out.push_back(a.name);
    return out;
}

}  // namespace

TEST_CASE("artists run by their first owned release, albums oldest first") {
    std::vector<Album> albums{
        album("Graduation", "Kanye West", 2007),
        album("Abbey Road", "The Beatles", 1969),
        album("Please Please Me", "The Beatles", 1963),
        album("The College Dropout", "Kanye West", 2004),
        album("Blue", "Joni Mitchell", 1971),
    };
    CHECK(titles(chronologicalByArtist(albums, {})) ==
          Titles{"Please Please Me", "Abbey Road", "Blue", "The College Dropout", "Graduation"});
}

TEST_CASE("ties and missing years fall back to names") {
    std::vector<Album> albums{
        album("Zeta", "Zed", 2000),
        album("Beta", "The Alpha", 2000),
        album("Undated B", "Nobody", std::nullopt),
        album("Undated A", "Anybody", std::nullopt),
        album("Late", "Mixed", std::nullopt),
        album("Early", "Mixed", 1990),
        album("A Second", "Zed", 2000),
    };
    CHECK(titles(chronologicalByArtist(albums, {})) ==
          Titles{"Early", "Late", "Beta", "A Second", "Zeta", "Undated A", "Undated B"});
}

TEST_CASE("merged aliases count as one artist") {
    std::vector<Album> albums{
        album("Donda", "Ye", 2021, "ye"),
        album("Rumours", "Fleetwood Mac", 1977),
        album("808s", "Kanye West", 2008, "kanye"),
        album("Late Registration", "Kanye West", 2005, "kanye"),
        album("Blonde", "Frank Ocean", 2016),
    };
    Names names{{"ye", "Kanye West"}, {"kanye", "Kanye West"}};
    CHECK(titles(chronologicalByArtist(albums, names)) ==
          Titles{"Rumours", "Late Registration", "808s", "Donda", "Blonde"});
}

TEST_CASE("top rated: same rating runs chronologically by artist") {
    auto rated = [](Album a, int r) { a.userRating = r; return a; };
    std::vector<Album> albums{
        rated(album("Graduation", "Kanye West", 2007), 5),
        rated(album("Blue", "Joni Mitchell", 1971), 4),
        rated(album("Abbey Road", "The Beatles", 1969), 5),
        rated(album("The College Dropout", "Kanye West", 2004), 5),
        album("Unrated", "Someone", 1960),
    };
    CHECK(titles(topRatedChronological(albums, {})) ==
          Titles{"Abbey Road", "The College Dropout", "Graduation", "Blue", "Unrated"});
}
