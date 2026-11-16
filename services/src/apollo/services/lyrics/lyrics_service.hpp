// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/lyrics/lyrics_finder.hpp"
#include "apollo/services/lyrics/file_lyrics_store.hpp"
#include "apollo/services/lyrics/qt_lyrics_http.hpp"
#include "apollo/services/lyrics/word_lyrics_service.hpp"

namespace apollo::services {

/// Desktop lyrics: core's finder with one JSON file per song under `dir`, plus word lyrics when an aligner is set.
/// Every call blocks; run them on a worker so a stopped job (song change, shutdown) cancels retries and polling.
class LyricsService {
public:
    LyricsService(SubsonicApi& api, std::filesystem::path dir, std::unique_ptr<WordLyricsService> words = nullptr);
    LyricsService(const LyricsService&) = delete;
    LyricsService& operator=(const LyricsService&) = delete;

    std::optional<Lyrics> lyrics(const Song& song);
    std::optional<Lyrics> cached(const std::string& songId);
    /// Does nothing without an aligner. See WordLyricsService::upgrades.
    void upgrades(const Song& song, const WordLyricsService::OnUpgrade& onUpgrade);

private:
    FileLyricsStore store_;
    QtLyricsHttp http_;
    LyricsFinder finder_;
    std::unique_ptr<WordLyricsService> words_;
};

}  // namespace apollo::services
