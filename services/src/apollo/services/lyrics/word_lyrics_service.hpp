// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "apollo/lyrics/lyrics.hpp"
#include "apollo/model/models.hpp"
#include "apollo/services/exec/cancel.hpp"
#include "apollo/services/lyrics/word_lyrics_client.hpp"

namespace apollo::services {

/// Word-level lyrics from the aligner, kept per machine (`<cacheDir>/<songId>.json`) so a laptop works offline.
class WordLyricsService {
public:
    using OnUpgrade = std::function<void(const Lyrics&)>;
    using Sleep = std::function<void(std::chrono::milliseconds)>;

    WordLyricsService(WordLyricsClient client, std::filesystem::path cacheDir,
                      std::chrono::milliseconds poll = std::chrono::milliseconds(5'000),
                      std::chrono::milliseconds giveUp = std::chrono::milliseconds(180'000),
                      Sleep sleep = cancellableSleep);

    /// The offline copy, if it is ready.
    std::optional<Lyrics> cached(const std::string& songId);

    /// Blocks on a worker, calling onUpgrade with each better version of the song's lyrics: the offline copy, then
    /// a newer alignment; or, with no copy, polls the aligner until it is ready, refuses, or giveUp passes.
    /// Throws ApiError("Cancelled") once the current job is stopped (e.g. the song changed).
    void upgrades(const Song& song, const OnUpgrade& onUpgrade);

private:
    std::optional<WordRecord> readCopy(const std::string& songId);
    void writeCopy(const WordRecord& record);
    void deleteCopy(const std::string& songId);
    std::filesystem::path copyFile(const std::string& songId) const;

    WordLyricsClient client_;
    std::filesystem::path cacheDir_;
    std::chrono::milliseconds poll_;
    std::chrono::milliseconds giveUp_;
    Sleep sleep_;
};

}  // namespace apollo::services
