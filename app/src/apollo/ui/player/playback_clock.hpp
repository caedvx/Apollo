// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QAbstractAnimation>
#include <cstdint>
#include <functional>
#include <optional>

namespace apollo::ui::player {

/// Playback position advanced every frame from the last reported one, so anything drawn off it moves smoothly
/// between the player's updates (port of player/PlaybackClock). A report close to the running clock is eased in
/// over a few frames and never runs the clock backwards; anything further off is a seek or a song change and is
/// taken as is. Plain logic: the caller feeds it reports and frame times.
class PlaybackClock {
public:
    static constexpr std::int64_t SEEK_SNAP_MS = 250;
    static constexpr double CORRECTION = 0.15;

    /// A state update. Repeating the same position and play state changes nothing, as in the old UI toolkit's keyed effect.
    void report(std::int64_t reportedMs, bool playing);
    /// One frame `dtMs` after the last; does nothing while paused.
    void advance(std::int64_t dtMs);
    std::int64_t position() const { return position_; }
    bool playing() const { return playing_; }

private:
    std::int64_t position_ = 0;
    std::int64_t drift_ = 0;
    std::optional<std::int64_t> reported_;
    bool playing_ = false;
};

/// Calls `tick(dtMs)` once per animation frame (Qt's vsync-driven animation clock) while running.
class FrameTicker : public QAbstractAnimation {
    Q_OBJECT
public:
    FrameTicker(std::function<void(std::int64_t)> tick, QObject* parent);
    int duration() const override { return -1; }
    /// Starts if stopped; the first frame has dt 0.
    void run();

protected:
    void updateCurrentTime(int ms) override;

private:
    std::function<void(std::int64_t)> tick_;
    int last_ = 0;
};

}  // namespace apollo::ui::player
