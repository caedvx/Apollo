// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo::ui {

/// Home's album orders, in chip order (Pages AlbumSort). The first is the default.
enum class HomeSort { ArtistChrono, Name, ArtistAZ, Newest, Frequent, Random, Favourites, TopRated };

inline constexpr std::array<HomeSort, 8> HOME_SORTS{HomeSort::ArtistChrono, HomeSort::Name,   HomeSort::ArtistAZ,
                                                     HomeSort::Newest,       HomeSort::Frequent, HomeSort::Random,
                                                     HomeSort::Favourites,   HomeSort::TopRated};

namespace home_sort {

/// The chip's label: "Artist (chronological)", "A–Z", ...
QString label(HomeSort sort);
/// The getAlbumList2 type the albums are fetched with.
QString apiType(HomeSort sort);
/// Puts albums fetched with apiType(sort) in the order the sort promises. `names` maps an artist id to its merged
/// alias name (ArtistAliases::names). ArtistChrono and TopRated run artists by their first year
/// (album_order); Artist A–Z sorts by artist name ignoring a leading "the ", then year; the rest keep the server's.
std::vector<Album> arrange(HomeSort sort, std::vector<Album> albums,
                           const std::unordered_map<std::string, std::string>& names);

/// Where to pick the grid back up: the album that was at the top, else the same index clamped to the list
/// (CdShelf resumeIndex).
int resumeIndex(const std::vector<Album>& albums, const std::string& albumId, int fallback);

}  // namespace home_sort
}  // namespace apollo::ui
