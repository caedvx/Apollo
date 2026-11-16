// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apollo::services {

/// Strict matching of online catalogue entries to a library album; a wrong cover is worse than a soft one.
namespace art_match {

inline constexpr std::string_view COVER_ART_ARCHIVE = "https://coverartarchive.org";

std::string norm(std::string_view s);

/// Titles worth searching for: "1991. Metallica" -> "Metallica", edition notes dropped, "a / b" also as "a" and "b".
std::vector<std::string> titles(std::string_view album);

/// "MF DOOM • MF Doom" or "Kanye West; Lil Wayne" -> each name.
std::vector<std::string> artists(const std::optional<std::string>& artist);

/// Artwork URL (1500 px) from an iTunes album search, only for the same album by one of `artists`.
/// Albums beat singles and EPs of the same name; "Led Zeppelin IV" counts as "IV" by Led Zeppelin.
std::optional<std::string> itunes(std::string_view body, std::string_view album, const std::vector<std::string>& artists);

/// Cover Art Archive front images for release groups with the same title, best score first.
std::vector<std::string> releaseGroups(std::string_view body, std::string_view album,
                                       std::string_view coverArtArchive = COVER_ART_ARCHIVE);

}  // namespace art_match

}  // namespace apollo::services
