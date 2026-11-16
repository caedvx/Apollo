// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/lyrics/file_lyrics_store.hpp"

#include <utility>

#include <nlohmann/json.hpp>

#include "apollo/services/lyrics/text_file.hpp"

namespace apollo::services {

namespace {

constexpr std::string_view NONE = "not-found-v2";

std::optional<LyricsStore::Entry> decode(const std::string& text) {
    if (text == NONE) return LyricsStore::NotFound{};
    const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
    if (!json.is_object()) return std::nullopt;
    try {
        if (json.contains("lyrics")) {
            return LyricsStore::Found{json.at("lyrics").get<Lyrics>(), json.at("final").get<bool>()};
        }
    } catch (const nlohmann::json::exception&) {
        // Not the current shape; try the old one below.
    }
    // Written by an earlier version: unsynced ones get one more look online; old misses are retried.
    try {
        auto lyrics = json.get<Lyrics>();
        const bool final = lyrics.synced;
        return LyricsStore::Found{std::move(lyrics), final};
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

}  // namespace

FileLyricsStore::FileLyricsStore(std::filesystem::path dir) : dir_(std::move(dir)) {}

std::filesystem::path FileLyricsStore::file(const std::string& songId) const { return dir_ / (songId + ".json"); }

std::optional<LyricsStore::Entry> FileLyricsStore::get(const std::string& songId) {
    const auto text = readTextFile(file(songId));
    if (!text) return std::nullopt;
    return decode(*text);
}

void FileLyricsStore::put(const Song& song, const Entry& entry) {
    std::string text;
    if (const auto* found = std::get_if<Found>(&entry)) {
        const nlohmann::json json = {{"lyrics", found->lyrics}, {"final", found->final}};
        text = json.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    } else {
        text = NONE;
    }
    writeTextFileAtomically(file(song.id), text);
}

}  // namespace apollo::services
