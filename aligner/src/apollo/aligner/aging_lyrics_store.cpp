// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/aging_lyrics_store.hpp"

#include <chrono>
#include <system_error>
#include <utility>
#include <variant>

namespace apollo::aligner {

AgingLyricsStore::AgingLyricsStore(std::filesystem::path dir, std::int64_t maxMissAgeMs, Clock clock)
    : dir_(std::move(dir)), maxMissAgeMs_(maxMissAgeMs), clock_(std::move(clock)), files_(dir_) {}

std::optional<LyricsStore::Entry> AgingLyricsStore::get(const std::string& songId) {
    auto entry = files_.get(songId);
    if (!entry || !std::holds_alternative<NotFound>(*entry)) return entry;

    std::error_code error;
    const auto written = std::filesystem::last_write_time(dir_ / (songId + ".json"), error);
    if (error) return std::nullopt;
    // file_clock and system_clock have different epochs; clock_cast converts between them.
    const auto writtenMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::clock_cast<std::chrono::system_clock>(written).time_since_epoch()).count();
    if (clock_() - writtenMs > maxMissAgeMs_) return std::nullopt;
    return entry;
}

void AgingLyricsStore::put(const Song& song, const Entry& entry) { files_.put(song, entry); }

}  // namespace apollo::aligner
