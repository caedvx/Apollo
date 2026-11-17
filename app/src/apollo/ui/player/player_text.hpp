// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <cstdint>
#include <optional>

#include "apollo/services/api/player_state.hpp"

// The player bar's pure rules (port of common/Format and the bits of player/Player that are plain logic), kept
// apart from the items so tests can check them without a window.
namespace apollo::ui::player {

/// "m:ss"; negative times show as 0:00.
QString formatTime(std::int64_t ms);
/// "44.1 kHz", "48 kHz": whole kHz without a decimal, otherwise truncated to tenths.
QString formatRate(int hz);
/// What reaches the DAC, or nothing when the path isn't known yet: EQ, resampling, volume and Bit-perfect, in that order.
std::optional<QString> audioPathLabel(const std::optional<services::AudioPath>& path, int volume = 100);

/// Material icon for the volume button: off at 0, down under 50, up otherwise.
QString volumeIcon(int volume);
/// What the mute button sets: 0 when sound is on, otherwise the volume from before muting (at least 10).
int muteTarget(int volume, int before);

/// Seek position for a slider fraction; a zero duration counts as 1 ms so the maths never divides by zero.
std::int64_t seekMs(double fraction, std::int64_t durationMs);
/// Slider fraction for a position, clamped to 0..1.
double seekFraction(std::int64_t positionMs, std::int64_t durationMs);

}  // namespace apollo::ui::player
