// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/lyrics/word_lyrics_service.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <string_view>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "apollo/services/config/atomic_file.hpp"

namespace apollo::services {

namespace {

constexpr std::array<std::string_view, 3> TERMINAL = {"REJECTED", "NO_LYRICS", "UNSUPPORTED_LANGUAGE"};

bool isTerminal(const std::string& status) { return std::ranges::find(TERMINAL, status) != TERMINAL.end(); }

bool isSafe(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
}

// the old app replaces each UTF-16 unit outside [A-Za-z0-9_.-] with '_'. Per UTF-8 sequence that is one '_', or two for a
// 4-byte sequence (a surrogate pair), so file names match the old app's.
std::string safe(const std::string& id) {
    std::string out;
    for (unsigned char c : id) {
        if (c < 0x80) out += isSafe(static_cast<char>(c)) ? static_cast<char>(c) : '_';
        else if (c >= 0xC0) out += '_';  // one per code point, as regex replaces it
        // Continuation bytes (10xxxxxx) belong to the sequence already replaced.
    }
    return out;
}

void emit(const WordLyricsService::OnUpgrade& onUpgrade, const Lyrics& lyrics) {
    throwIfStopped();
    onUpgrade(lyrics);
}

}  // namespace

WordLyricsService::WordLyricsService(WordLyricsClient client, std::filesystem::path cacheDir,
                                     std::chrono::milliseconds poll, std::chrono::milliseconds giveUp, Sleep sleep)
    : client_(std::move(client)),
      cacheDir_(std::move(cacheDir)),
      poll_(poll),
      giveUp_(giveUp),
      sleep_(std::move(sleep)) {}

std::filesystem::path WordLyricsService::copyFile(const std::string& songId) const {
    return cacheDir_ / (safe(songId) + ".json");
}

std::optional<WordRecord> WordLyricsService::readCopy(const std::string& songId) {
    const auto text = readTextFile(copyFile(songId));
    if (!text) return std::nullopt;
    try {
        auto record = nlohmann::json::parse(*text).get<WordRecord>();
        if (record.status == "READY" && record.lyrics) return record;
    } catch (const nlohmann::json::exception&) {
    }
    return std::nullopt;
}

void WordLyricsService::writeCopy(const WordRecord& record) {
    try {
        const nlohmann::json json = record;
        writeFileAtomically(copyFile(record.songId), json.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
    } catch (const std::exception&) {
        // Losing the offline copy only costs a later download.
    }
}

void WordLyricsService::deleteCopy(const std::string& songId) {
    std::error_code ignored;
    std::filesystem::remove(copyFile(songId), ignored);
}

std::optional<Lyrics> WordLyricsService::cached(const std::string& songId) {
    auto copy = readCopy(songId);
    if (!copy) return std::nullopt;
    return std::move(copy->lyrics);
}

void WordLyricsService::upgrades(const Song& song, const OnUpgrade& onUpgrade) {
    if (const auto copy = readCopy(song.id)) {
        emit(onUpgrade, *copy->lyrics);
        // Cached: quietly pick up a re-aligned version, never wait on it.
        const auto response = client_.get(song.id);
        if (!response || !response->record || response->record->version <= copy->version) return;
        const WordRecord& fresh = *response->record;
        if (fresh.status == "READY" && fresh.lyrics) {
            writeCopy(fresh);
            emit(onUpgrade, *fresh.lyrics);
        } else {
            deleteCopy(song.id);
        }
        return;
    }

    client_.prioritise(song.id);
    std::chrono::milliseconds waited{0};
    while (waited <= giveUp_) {
        const auto response = client_.get(song.id);
        if (response && response->status == "READY" && response->record && response->record->status == "READY" &&
            response->record->lyrics) {
            writeCopy(*response->record);
            emit(onUpgrade, *response->record->lyrics);
            return;
        }
        if (response && isTerminal(response->status)) return;
        sleep_(poll_);
        waited += poll_;
    }
}

}  // namespace apollo::services
