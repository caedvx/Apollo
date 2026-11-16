// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apollo::services::pipewire_check {

inline constexpr std::array<int, 6> BIT_PERFECT_RATES{44100, 48000, 88200, 96000, 176400, 192000};

/// Rates from `pw-metadata -n settings 0 clock.allowed-rates`.
std::vector<int> parseAllowedRates(std::string_view out);
/// Lowest channel percentage from `pactl get-sink-volume` (locale-proof: only the `N%` parts are read).
std::optional<int> parseVolume(std::string_view out);

std::vector<int> allowedRates();
std::optional<int> sinkVolumePercent();

/// Shared-mode problems that break bit-perfect playback: a scaled volume, rates PipeWire would resample.
std::vector<std::string> warnings(std::optional<int> volume, const std::vector<int>& allowedRates);
std::vector<std::string> current();

}  // namespace apollo::services::pipewire_check
