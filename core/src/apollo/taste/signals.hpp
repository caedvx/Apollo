// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>

namespace apollo::signals {

inline constexpr std::int64_t EARLY_CAP_MS = 30'000;

/// Left before 30 s or a quarter of the song, whichever comes first.
constexpr bool isEarlySkip(std::int64_t positionMs, std::int64_t durationMs) {
    return durationMs > 0 && positionMs < std::min(EARLY_CAP_MS, durationMs / 4);
}

constexpr bool isFullPlay(std::int64_t positionMs, std::int64_t durationMs) {
    return durationMs > 0 && positionMs * 5 >= durationMs * 4;
}

}  // namespace apollo::signals
