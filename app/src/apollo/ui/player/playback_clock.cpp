// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/playback_clock.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace apollo::ui::player {

void PlaybackClock::report(std::int64_t reportedMs, bool playing) {
    if (reported_ == reportedMs && playing_ == playing) return;
    const bool first = !reported_;
    reported_ = reportedMs;
    playing_ = playing;
    const std::int64_t error = reportedMs - position_;
    if (first || !playing || std::llabs(error) > SEEK_SNAP_MS) {
        position_ = reportedMs;
        drift_ = 0;
    } else {
        drift_ = error;
    }
}

void PlaybackClock::advance(std::int64_t dtMs) {
    if (!playing_) return;
    // the old app's roundToLong rounds halves up (floor(x + 0.5)), unlike llround.
    const auto eased = static_cast<std::int64_t>(std::floor(static_cast<double>(drift_) * CORRECTION + 0.5));
    const std::int64_t step = std::max(eased, -dtMs);
    drift_ -= step;
    position_ += dtMs + step;
}

FrameTicker::FrameTicker(std::function<void(std::int64_t)> tick, QObject* parent)
    : QAbstractAnimation(parent), tick_(std::move(tick)) {}

void FrameTicker::run() {
    if (state() == Running) return;
    last_ = 0;
    start();
}

void FrameTicker::updateCurrentTime(int ms) {
    const int dt = ms - last_;
    last_ = ms;
    tick_(dt);
}

}  // namespace apollo::ui::player
