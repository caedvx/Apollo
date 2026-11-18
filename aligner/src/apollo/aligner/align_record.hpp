// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "apollo/lyrics/lyrics.hpp"
#include "apollo/model/models.hpp"

namespace apollo::aligner {

/// Bump when the alignment pipeline (onnx_aligner, word_timing), the language rule or the Gate defaults change:
/// aligned READY and REJECTED records from an older version are then redone in the background.
/// 1: in-process models, whole-song pass with per-line fallback, word ends from the voice, stricter English.
inline constexpr int CURRENT_ALIGN_VERSION = 1;

enum class AlignStatus { Ready, Rejected, NoLyrics, UnsupportedLanguage };

/// "READY", "REJECTED", "NO_LYRICS", "UNSUPPORTED_LANGUAGE": the names the JSON uses.
std::string_view statusName(AlignStatus status);
std::optional<AlignStatus> parseStatus(std::string_view name);

/// One song's result, stored as `<songId>.json` in the record store and served by GET /v1/words.
struct AlignRecord {
    std::string songId;
    std::string matchKey;
    /// sourceHash() of the lyrics it was made from; "" for NO_LYRICS.
    std::string sourceHash;
    AlignStatus status = AlignStatus::NoLyrics;
    std::optional<Lyrics> lyrics;
    std::optional<std::string> language;
    /// Set only by the GPU aligner; hand-authored word lyrics have none.
    std::optional<float> meanScore;
    /// Milliseconds since the epoch when it was written.
    std::int64_t version = 0;
    int alignVersion = 0;

    bool operator==(const AlignRecord&) const = default;
};

/// Made by the GPU aligner under an older CURRENT_ALIGN_VERSION; hand-authored words carry no score.
bool outdated(const AlignRecord& record, int currentAlignVersion);

/// "mbid:<id>" when the song has a MusicBrainz id, else "tag:<artist>|<title>|<seconds>" with artist and title
/// lowercased and stripped to letters and digits. Finds a record again after the song is re-tagged or re-added.
std::string matchKey(const Song& song);

/// SHA-256 (hex) over the lyrics' synced flag and each line's start and text, so changed lyrics are realigned.
std::string sourceHash(const Lyrics& lyrics);

}  // namespace apollo::aligner
