// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "apollo/model/models.hpp"

/// Subsonic JSON -> core models. Unknown keys are ignored; a missing required key ("id", or "name" on an artist)
/// or a value of the wrong type throws nlohmann::json::exception, which the client turns into ApiError.
namespace apollo::services::subsonic_dto {

/// A JSON number as a whole number in [min, max]. A float counts only when it has no fraction (180.0); anything else
/// throws nlohmann::json::exception instead of the undefined behaviour of get<int>() on an out-of-range double.
std::int64_t wholeNumber(const nlohmann::json& v, std::int64_t min, std::int64_t max);
int toInt(const nlohmann::json& v);
std::int64_t toInt64(const nlohmann::json& v);

Song song(const nlohmann::json& j);
Album album(const nlohmann::json& j);
Artist artist(const nlohmann::json& j);
Playlist playlist(const nlohmann::json& j);
Genre genre(const nlohmann::json& j);

/// The objects in j[key] (absent or null -> empty).
std::vector<nlohmann::json> list(const nlohmann::json& j, std::string_view key);

std::vector<Song> songs(const nlohmann::json& j, std::string_view key);
std::vector<Album> albums(const nlohmann::json& j, std::string_view key);
std::vector<Artist> artists(const nlohmann::json& j, std::string_view key);

}  // namespace apollo::services::subsonic_dto
