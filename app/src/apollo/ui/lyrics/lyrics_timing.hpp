// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QRectF>
#include <cstdint>
#include <optional>
#include <vector>

#include "apollo/lyrics/lyrics.hpp"

namespace apollo::ui::lyrics {

// Numbers from player/LyricsView.
/// Lyrics are judged this far ahead of the audio so the highlight lands with the voice, not after it.
inline constexpr std::int64_t LEAD_MS = 120;
/// A silence longer than this after a line's last word gets its own "♪" row...
inline constexpr std::int64_t GAP_MIN_MS = 5'000;
/// ...which takes the focus this long after the word ends.
inline constexpr std::int64_t GAP_AFTER_WORD_MS = 500;
/// After the listener scrolls, the view stops following the song for this long.
inline constexpr int FOLLOW_RESUME_MS = 4'000;
/// How bright the unsung part of the active line is.
inline constexpr double DIM = 0.42;
/// Lines fade in over this many pixels at the top of the view.
inline constexpr double TOP_FADE = 20;
/// Font sizes: every line, and the one being sung.
inline constexpr double SIZE = 20;
inline constexpr double ACTIVE_SIZE = 28;
/// Lines other than the focus, when synced.
inline constexpr double INACTIVE_ALPHA = 0.45;
inline constexpr double NEAR_BLUR = 1;
inline constexpr double FAR_BLUR = 2.5;
/// Words of a swept line are this many ems apart.
inline constexpr double WORD_SPACE_EM = 0.27;
inline constexpr double LINE_HEIGHT_EM = 1.3;
/// The "♪" of a break pulses between these alphas, one way in this long.
inline constexpr double PULSE_LOW = 0.35;
inline constexpr int PULSE_MS = 900;

/// A row of the list: a lyric line, or the instrumental break after one.
struct Row {
    enum class Kind { Line, Break };
    Kind kind = Kind::Line;
    /// Line: its index. Break: the line it follows.
    int line = 0;
    /// Break: when it takes the focus.
    std::int64_t fromMs = 0;
    bool operator==(const Row&) const = default;
};

std::vector<Row> rowsOf(const Lyrics& lyrics);

/// The row that has the focus at `positionMs` (already led by LEAD_MS); -1 before the first line or when unsynced.
int focusRow(const Lyrics& lyrics, const std::vector<Row>& rows, std::int64_t positionMs);

/// How far word `word` of line `line` is sung at `positionMs`: 1 done, 0 not reached, or part-way.
float sweep(const Lyrics& lyrics, int line, int word, std::int64_t positionMs);

/// True when the line's word timings match its words one to one, so it can be swept word by word.
bool sweepable(const LyricLine& line);

/// Where a click on the row seeks: the line's start, or for a break the next line's. None for unsynced lines.
std::optional<std::int64_t> seekTarget(const Lyrics& lyrics, const Row& row);

/// The edge fade at `y` in a view `height` tall: 0 at the very top, 1 below TOP_FADE, back to 0 over the last 15 %.
double fadeMask(double y, double height);

/// The break note's alpha `ms` into its pulse (the old UI toolkit's infiniteRepeatable(tween(900), Reverse)).
double pulse(std::int64_t ms);

/// the old UI toolkit's FlowRow: boxes `widths` wide and `lineHeight` tall placed left to right `space` apart, wrapping before a
/// box that would pass `maxWidth`; each row is centred when `centred`.
std::vector<QRectF> flow(const std::vector<double>& widths, double space, double lineHeight, double maxWidth,
                         bool centred);

}  // namespace apollo::ui::lyrics
