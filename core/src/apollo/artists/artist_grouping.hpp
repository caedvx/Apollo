// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo {

/** A MusicBrainz artist a library name may be. */
struct Candidate {
    std::string mbid;
    int score = 0;
    bool operator==(const Candidate&) const = default;
};

/** Which library artists are the same person or group, and the name shown for each. */
class ArtistAliases {
public:
    ArtistAliases() = default;
    ArtistAliases(std::unordered_map<std::string, std::string> primaryOf,
                  std::unordered_map<std::string, std::vector<std::string>> membersOf,
                  std::unordered_map<std::string, std::string> nameOf);

    std::string primary(const std::string& id) const;
    std::vector<std::string> members(const std::string& id) const;
    std::optional<std::string> name(const std::string& id) const;
    /** Display name for every library artist id. */
    std::unordered_map<std::string, std::string> names() const;
    std::unordered_map<std::string, std::string> byName() const;
    static ArtistAliases empty();

private:
    std::unordered_map<std::string, std::string> primaryOf_;
    std::unordered_map<std::string, std::vector<std::string>> membersOf_;
    std::unordered_map<std::string, std::string> nameOf_;
};

namespace artist_grouping {

inline constexpr int STRONG = 95;
inline constexpr int CLEAR_GAP = 5;

/**
 * Merges artists that resolve to the same MusicBrainz identity. A Navidrome-tagged MBID wins;
 * otherwise a strong search match is used, and an ambiguous name prefers an identity already in the library.
 */
ArtistAliases group(const std::vector<Artist>& artists,
                    const std::unordered_map<std::string, std::vector<Candidate>>& candidatesByName);

/** Returns no candidates for malformed JSON; entries without an "id" are skipped. */
std::vector<Candidate> parseMusicBrainzSearch(std::string_view body);

}  // namespace artist_grouping
}  // namespace apollo
