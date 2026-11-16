// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "apollo/model/models.hpp"

inline apollo::Song song(std::string id, std::optional<std::string> artistId = "ar1") {
    apollo::Song s;
    s.title = "Song " + id;
    s.id = std::move(id);
    s.artist = "Artist";
    s.artistId = std::move(artistId);
    s.durationSec = 200;
    s.suffix = "flac";
    s.samplingRate = 44100;
    s.bitDepth = 16;
    return s;
}

inline std::vector<apollo::Song> songs(const std::string& prefix, int from, int toInclusive) {
    std::vector<apollo::Song> out;
    for (int n = from; n <= toInclusive; ++n) out.push_back(song(prefix + std::to_string(n)));
    return out;
}
