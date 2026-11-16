// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo::album_order {

/**
 * Artists in the order they first appear in the owned library (earliest album year),
 * each artist's albums oldest first. Names break ties; undated artists and albums go last.
 * `names` maps artist ids to their merged identity so aliases group together.
 */
std::vector<Album> chronologicalByArtist(const std::vector<Album>& albums,
                                         const std::unordered_map<std::string, std::string>& names);

/** Highest rated first; albums sharing a rating run in chronologicalByArtist order, unrated last. */
std::vector<Album> topRatedChronological(const std::vector<Album>& albums,
                                         const std::unordered_map<std::string, std::string>& names);

}  // namespace apollo::album_order
