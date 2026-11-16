// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/lyrics/lyrics_service.hpp"

#include <utility>

#include "apollo/services/exec/cancel.hpp"

namespace apollo::services {

LyricsService::LyricsService(SubsonicApi& api, std::filesystem::path dir, std::unique_ptr<WordLyricsService> words)
    : store_(std::move(dir)), finder_(api, http_, store_, cancellableSleep), words_(std::move(words)) {}

std::optional<Lyrics> LyricsService::lyrics(const Song& song) { return finder_.lyrics(song); }

std::optional<Lyrics> LyricsService::cached(const std::string& songId) { return finder_.cached(songId); }

void LyricsService::upgrades(const Song& song, const WordLyricsService::OnUpgrade& onUpgrade) {
    if (words_) words_->upgrades(song, onUpgrade);
}

}  // namespace apollo::services
