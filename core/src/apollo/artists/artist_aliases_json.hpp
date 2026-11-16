// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "apollo/artists/artist_grouping.hpp"

namespace apollo {

/// artists.json: each library artist name looked up on MusicBrainz and the candidates found, in file order.
using ArtistCache = std::vector<std::pair<std::string, std::vector<Candidate>>>;

/// Pretty-printed like the old app (4-space indent, no trailing newline), so the files stay interchangeable.
std::string artistCacheToJson(const ArtistCache& cache);
/// nullopt for malformed JSON or an entry missing "mbid" or "score"; unknown keys are ignored.
std::optional<ArtistCache> artistCacheFromJson(std::string_view text);

/// The cache in the shape artist_grouping::group takes.
std::unordered_map<std::string, std::vector<Candidate>> candidatesByName(const ArtistCache& cache);

}  // namespace apollo
