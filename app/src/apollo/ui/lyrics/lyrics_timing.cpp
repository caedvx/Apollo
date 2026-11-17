// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/lyrics/lyrics_timing.hpp"

#include <QEasingCurve>
#include <algorithm>
#include <cmath>

namespace apollo::ui::lyrics {

namespace {

bool blank(const LyricLine& line) { return tokens(line.text).empty(); }

}  // namespace

std::vector<Row> rowsOf(const Lyrics& lyrics) {
    std::vector<Row> rows;
    const auto& lines = lyrics.lines;
    for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
        rows.push_back(Row{Row::Kind::Line, i});
        const LyricLine& line = lines[static_cast<std::size_t>(i)];
        if (!line.words || line.words->empty()) continue;
        const std::int64_t lastEnd = line.words->back().endMs;
        if (i + 1 >= static_cast<int>(lines.size())) continue;
        const LyricLine& next = lines[static_cast<std::size_t>(i + 1)];
        if (blank(next) || !next.startMs) continue;
        if (!blank(line) && *next.startMs - lastEnd > GAP_MIN_MS) {
            rows.push_back(Row{Row::Kind::Break, i, lastEnd + GAP_AFTER_WORD_MS});
        }
    }
    return rows;
}

int focusRow(const Lyrics& lyrics, const std::vector<Row>& rows, std::int64_t positionMs) {
    const int line = lyrics.indexAt(positionMs);
    if (line < 0) return -1;
    const auto found = std::ranges::find(rows, Row{Row::Kind::Line, line});
    if (found == rows.end()) return -1;
    const int lineRow = static_cast<int>(found - rows.begin());
    const auto after = static_cast<std::size_t>(lineRow + 1);
    if (after < rows.size() && rows[after].kind == Row::Kind::Break && positionMs >= rows[after].fromMs) {
        return lineRow + 1;
    }
    return lineRow;
}

float sweep(const Lyrics& lyrics, int line, int word, std::int64_t positionMs) {
    const LyricPosition at = lyrics.positionAt(positionMs);
    if (at.line != line) return at.line > line ? 1.0f : 0.0f;
    if (word < at.word) return 1.0f;
    if (word > at.word) return 0.0f;
    return at.wordProgress;
}

bool sweepable(const LyricLine& line) { return line.words && tokens(line.text).size() == line.words->size(); }

std::optional<std::int64_t> seekTarget(const Lyrics& lyrics, const Row& row) {
    const auto& lines = lyrics.lines;
    if (row.kind == Row::Kind::Line) return lines[static_cast<std::size_t>(row.line)].startMs;
    const auto next = static_cast<std::size_t>(row.line + 1);
    return next < lines.size() ? lines[next].startMs : std::nullopt;
}

double fadeMask(double y, double height) {
    if (height <= 0) return 1;
    const double top = std::clamp(TOP_FADE / height, 0.0, 0.5);
    const double f = y / height;
    double mask = 1;
    if (f < top) mask = top > 0 ? f / top : 1;
    else if (f > 0.85) mask = (1 - f) / 0.15;
    return std::clamp(mask, 0.0, 1.0);
}

double pulse(std::int64_t ms) {
    // the old UI toolkit's default tween easing, FastOutSlowIn; the way back plays the same curve backwards.
    static const QEasingCurve fastOutSlowIn = [] {
        QEasingCurve curve(QEasingCurve::BezierSpline);
        curve.addCubicBezierSegment(QPointF(0.4, 0.0), QPointF(0.2, 1.0), QPointF(1.0, 1.0));
        return curve;
    }();
    const std::int64_t leg = ms / PULSE_MS;
    const double t = static_cast<double>(ms % PULSE_MS) / PULSE_MS;
    const double progress = fastOutSlowIn.valueForProgress(leg % 2 == 0 ? t : 1 - t);
    return PULSE_LOW + (1 - PULSE_LOW) * progress;
}

std::vector<QRectF> flow(const std::vector<double>& widths, double space, double lineHeight, double maxWidth,
                         bool centred) {
    std::vector<QRectF> boxes;
    boxes.reserve(widths.size());
    std::size_t rowStart = 0;
    double x = 0;
    double y = 0;
    // Centres the boxes from rowStart up to here, which end at `right`.
    auto finishRow = [&](double right) {
        if (!centred) return;
        const double shift = std::max(0.0, (maxWidth - right) / 2);
        for (std::size_t i = rowStart; i < boxes.size(); ++i) boxes[i].translate(shift, 0);
    };
    for (double w : widths) {
        if (boxes.size() > rowStart && x + space + w > maxWidth) {
            finishRow(x);
            rowStart = boxes.size();
            x = 0;
            y += lineHeight;
        }
        const double left = boxes.size() > rowStart ? x + space : 0;
        boxes.emplace_back(left, y, w, lineHeight);
        x = left + w;
    }
    finishRow(x);
    return boxes;
}

}  // namespace apollo::ui::lyrics
