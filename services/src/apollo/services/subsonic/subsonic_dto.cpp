// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/subsonic/subsonic_dto.hpp"

#include <cmath>
#include <limits>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "apollo/text.hpp"

namespace apollo::services::subsonic_dto {

using Json = nlohmann::json;

namespace {

const Json* field(const Json& j, std::string_view key) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return nullptr;
    return &*it;
}

std::optional<std::string> optString(const Json& j, std::string_view key) {
    const Json* v = field(j, key);
    if (!v) return std::nullopt;
    return v->get<std::string>();
}

std::optional<int> optInt(const Json& j, std::string_view key) {
    const Json* v = field(j, key);
    if (!v) return std::nullopt;
    return toInt(*v);
}

std::string stringOr(const Json& j, std::string_view key, std::string fallback) {
    return optString(j, key).value_or(std::move(fallback));
}

int intOr(const Json& j, std::string_view key, int fallback) { return optInt(j, key).value_or(fallback); }

std::string required(const Json& j, std::string_view key) { return j.at(key).get<std::string>(); }

/// Subsonic marks favourites with a "starred" timestamp; its presence is what counts.
bool starred(const Json& j) { return field(j, "starred") != nullptr; }

/// Ratings of 0 mean "not rated".
std::optional<int> rating(const Json& j) {
    auto r = optInt(j, "userRating");
    return r && *r > 0 ? r : std::nullopt;
}

std::optional<std::string> musicBrainzId(const Json& j) {
    auto id = optString(j, "musicBrainzId");
    if (id && ascii::trim(*id).empty()) return std::nullopt;
    return id;
}

}  // namespace

std::int64_t wholeNumber(const Json& v, std::int64_t min, std::int64_t max) {
    if (v.is_number_unsigned()) {
        auto n = v.get<std::uint64_t>();
        if (max >= 0 && n <= static_cast<std::uint64_t>(max)) return static_cast<std::int64_t>(n);
    } else if (v.is_number_integer()) {
        auto n = v.get<std::int64_t>();
        if (n >= min && n <= max) return n;
    } else if (v.is_number_float()) {
        double d = v.get<double>();
        // max + 1.0 rather than max: for int64 max the double rounds up to 2^63, which is already out of range.
        bool whole = std::isfinite(d) && d == std::trunc(d);
        if (whole && d >= static_cast<double>(min) && d < static_cast<double>(max) + 1.0) {
            return static_cast<std::int64_t>(d);
        }
    } else {
        throw Json::type_error::create(302, "type must be number, but is " + std::string(v.type_name()), &v);
    }
    throw Json::out_of_range::create(406, "number " + v.dump() + " is not a whole number in range", &v);
}

int toInt(const Json& v) {
    return static_cast<int>(wholeNumber(v, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
}

std::int64_t toInt64(const Json& v) {
    return wholeNumber(v, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::max());
}

Song song(const Json& j) {
    return Song{
        .id = required(j, "id"),
        .title = stringOr(j, "title", ""),
        .artist = optString(j, "artist"),
        .artistId = optString(j, "artistId"),
        .album = optString(j, "album"),
        .albumId = optString(j, "albumId"),
        .coverArt = optString(j, "coverArt"),
        .durationSec = optInt(j, "duration"),
        .track = optInt(j, "track"),
        .discNumber = optInt(j, "discNumber"),
        .suffix = optString(j, "suffix"),
        .bitRate = optInt(j, "bitRate"),
        .samplingRate = optInt(j, "samplingRate"),
        .bitDepth = optInt(j, "bitDepth"),
        .starred = starred(j),
        .userRating = rating(j),
        .genre = optString(j, "genre"),
        .year = optInt(j, "year"),
        .playCount = optInt(j, "playCount"),
        .musicBrainzId = musicBrainzId(j),
    };
}

Album album(const Json& j) {
    return Album{
        .id = required(j, "id"),
        .name = stringOr(j, "name", ""),
        .artist = optString(j, "artist"),
        .artistId = optString(j, "artistId"),
        .coverArt = optString(j, "coverArt"),
        .year = optInt(j, "year"),
        .songCount = optInt(j, "songCount"),
        .starred = starred(j),
        .userRating = rating(j),
        .genre = optString(j, "genre"),
        .playCount = optInt(j, "playCount"),
        .musicBrainzId = musicBrainzId(j),
    };
}

Artist artist(const Json& j) {
    return Artist{
        .id = required(j, "id"),
        .name = required(j, "name"),
        .coverArt = optString(j, "coverArt"),
        .albumCount = optInt(j, "albumCount"),
        .starred = starred(j),
        .musicBrainzId = musicBrainzId(j),
    };
}

Playlist playlist(const Json& j) {
    return Playlist{
        .id = required(j, "id"),
        .name = stringOr(j, "name", ""),
        .songCount = intOr(j, "songCount", 0),
        .durationSec = intOr(j, "duration", 0),
        .coverArt = optString(j, "coverArt"),
        .owner = optString(j, "owner"),
        .comment = optString(j, "comment"),
    };
}

Genre genre(const Json& j) {
    return Genre{
        .name = stringOr(j, "value", ""),
        .songCount = intOr(j, "songCount", 0),
        .albumCount = intOr(j, "albumCount", 0),
    };
}

std::vector<Json> list(const Json& j, std::string_view key) {
    if (!j.is_object()) return {};
    const Json* v = field(j, key);
    if (!v) return {};
    return v->get<std::vector<Json>>();
}

std::vector<Song> songs(const Json& j, std::string_view key) {
    std::vector<Song> out;
    for (const Json& item : list(j, key)) out.push_back(song(item));
    return out;
}

std::vector<Album> albums(const Json& j, std::string_view key) {
    std::vector<Album> out;
    for (const Json& item : list(j, key)) out.push_back(album(item));
    return out;
}

std::vector<Artist> artists(const Json& j, std::string_view key) {
    std::vector<Artist> out;
    for (const Json& item : list(j, key)) out.push_back(artist(item));
    return out;
}

}  // namespace apollo::services::subsonic_dto
