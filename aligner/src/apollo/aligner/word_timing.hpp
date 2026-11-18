// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "apollo/aligner/align_job.hpp"
#include "apollo/aligner/ctc.hpp"
#include "apollo/lyrics/lyrics.hpp"

namespace apollo::aligner {

/// The characters an acoustic model can spell, and its blank class.
struct Vocabulary {
    std::unordered_map<char32_t, int> ids;
    int blank = 0;
};

/// Splits on Unicode whitespace, dropping empty pieces; these are the words that get timings.
std::vector<std::string> splitWords(std::string_view text);

/// The model classes that spell `word`: lowercased, "ё" folded to "е" when the model lacks it, curly single
/// quotes folded to "'", NFC-normalised, and every character the model can't spell dropped.
std::vector<int> wordTargets(std::string_view word, const Vocabulary& vocab);

struct TimedWord {
    std::int64_t startMs = 0;
    std::int64_t endMs = 0;
    std::string text;
    /// Mean token probability, rounded to three decimals; 0 for a word with nothing to align.
    float score = 0.0f;
    bool operator==(const TimedWord&) const = default;
};

struct TimedLine {
    std::int64_t startMs = 0;
    std::string text;
    std::vector<TimedWord> words;
    bool operator==(const TimedLine&) const = default;
};

using TimedLyrics = std::vector<TimedLine>;

/// Synced lyrics where every line has a start.
bool fullySynced(const Lyrics& lyrics);

/// One CTC pass over the lyrics. `whole` (or lyrics that aren't fully synced) aligns every non-blank line as one
/// segment over the whole song; otherwise each line is aligned in its own window, from 300 ms before its start
/// to 300 ms after the next line's. A segment that can't be aligned leaves its words at the running cursor with
/// score 0. Line starts are the synced ones, or else each line's first word.
TimedLyrics alignPass(const Emission& emission, std::int64_t audioMs, const Lyrics& lyrics, const Vocabulary& vocab,
                      bool whole);

/// Keeps the whole-song words of each line unless they start more than `toleranceMs` before the line's start or
/// end more than `toleranceMs` after the next line's start; such lines take their windowed words instead. Then
/// no word may start before the previous one ends. Line starts come from `windowed`.
TimedLyrics hybrid(const TimedLyrics& whole, const TimedLyrics& windowed, const Lyrics& lyrics,
                   std::int64_t toleranceMs = 1500);

/// Frames of `audio` (16 kHz) are 20 ms long.
inline constexpr int VOICE_FRAME_MS = 20;

/// RMS level of each 20 ms frame in dB, relative to the 95th percentile of all frames.
std::vector<float> loudnessDb(std::span<const float> audio);

struct VoiceEnds {
    float voicedDb = -30.0f;
    std::int64_t closeGapMs = 120;
    std::int64_t capMs = 3000;
};

/// Moves word ends to where the voice stops. A word followed within closeGapMs by the next word of the same line
/// ends where that word starts; otherwise its end moves forward while frames are louder than voicedDb, never past
/// the next word's start, nor past start + capMs (end + capMs for a line's last word).
void extendEnds(TimedLyrics& lyrics, std::span<const float> db, VoiceEnds rule = {});

/// The whole word-timing step. Each pass gets extendEnds() on the 16 kHz vocals, so hybrid() judges lines by their
/// voiced extent; for synced lyrics the whole-song and windowed passes are merged by hybrid(), otherwise the
/// whole-song pass stands alone. extendEnds() then runs once more on the result: a line's last word, whose limit
/// is its own end + 3 s, can reach up to 6 s past its aligned end while the voice holds.
TimedLyrics timeWords(const Emission& emission, std::int64_t audioMs, const Lyrics& lyrics, const Vocabulary& vocab,
                      std::span<const float> vocals16k);

/// Word timings and scores as the record store keeps them: synced lines, every line with its word list.
AlignOutput toAlignOutput(const TimedLyrics& timed);

}  // namespace apollo::aligner
