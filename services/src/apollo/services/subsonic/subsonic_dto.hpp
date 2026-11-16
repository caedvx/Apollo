// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "apollo/model/models.hpp"

/// Subsonic JSON -> core models. Unknown keys are ignored; a missing required key ("id", or "name" on an artist)
/// or a value of the wrong type throws nlohmann::json::exception, which the client turns into ApiError.
namespace apollo::services::subsonic_dto {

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
