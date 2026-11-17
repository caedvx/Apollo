// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <filesystem>

#include "apollo/aligner/record_store.hpp"
#include "apollo/services/lyrics/file_lyrics_store.hpp"

namespace apollo::aligner {

/// The app's FileLyricsStore, except that a remembered miss older than `maxMissAgeMs` (by file time) reads as
/// unknown, so lyrics added to the server or LRCLIB later are found. Found lyrics never expire.
class AgingLyricsStore : public LyricsStore {
public:
    explicit AgingLyricsStore(std::filesystem::path dir, std::int64_t maxMissAgeMs = 7 * 86'400'000LL,
                              Clock clock = systemMillis);

    std::optional<Entry> get(const std::string& songId) override;
    void put(const Song& song, const Entry& entry) override;

private:
    std::filesystem::path dir_;
    std::int64_t maxMissAgeMs_;
    Clock clock_;
    services::FileLyricsStore files_;
};

}  // namespace apollo::aligner
