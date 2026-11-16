// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "apollo/lyrics/lyrics_finder.hpp"

namespace apollo::services {

/// One file per song, `<dir>/<songId>.json`: `{"lyrics": {...}, "final": bool}` or the text `not-found-v2`.
/// Bare `{"synced": ..., "lines": [...]}` files from earlier versions still read; anything else is a miss.
class FileLyricsStore : public LyricsStore {
public:
    explicit FileLyricsStore(std::filesystem::path dir);

    std::optional<Entry> get(const std::string& songId) override;
    /// Throws ApiError when the file cannot be written.
    void put(const Song& song, const Entry& entry) override;

private:
    std::filesystem::path file(const std::string& songId) const;

    std::filesystem::path dir_;
};

}  // namespace apollo::services
