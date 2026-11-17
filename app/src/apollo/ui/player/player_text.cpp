// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/player_text.hpp"

#include <algorithm>

namespace apollo::ui::player {

QString formatTime(std::int64_t ms) {
    const std::int64_t s = std::max<std::int64_t>(ms / 1000, 0);
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QString formatRate(int hz) {
    if (hz % 1000 == 0) return QStringLiteral("%1 kHz").arg(hz / 1000);
    // the old app's (k * 10).toLong() / 10.0: truncated, not rounded, to one decimal.
    const auto tenths = static_cast<long long>(hz / 1000.0 * 10);
    return QStringLiteral("%1.%2 kHz").arg(tenths / 10).arg(tenths % 10);
}

std::optional<QString> audioPathLabel(const std::optional<services::AudioPath>& path, int volume) {
    if (!path) return std::nullopt;
    if (path->eqOn) return QStringLiteral("EQ on, not bit-perfect");
    if (!path->fileRate || !path->deviceRate) return std::nullopt;
    const int file = *path->fileRate;
    const int device = *path->deviceRate;
    if (file != device) return QStringLiteral("Resampled · %1 → %2").arg(formatRate(file), formatRate(device));
    if (volume < 100) return QStringLiteral("Exact rate · %1 · volume %2%").arg(formatRate(file)).arg(volume);
    QString label = QStringLiteral("Bit-perfect · %1").arg(formatRate(file));
    if (path->fileBits) label += QStringLiteral(" / %1-bit").arg(*path->fileBits);
    return label;
}

QString volumeIcon(int volume) {
    if (volume == 0) return QStringLiteral("volume_off");
    if (volume < 50) return QStringLiteral("volume_down");
    return QStringLiteral("volume_up");
}

int muteTarget(int volume, int before) { return volume > 0 ? 0 : std::max(before, 10); }

std::int64_t seekMs(double fraction, std::int64_t durationMs) {
    return static_cast<std::int64_t>(fraction * static_cast<double>(std::max<std::int64_t>(durationMs, 1)));
}

double seekFraction(std::int64_t positionMs, std::int64_t durationMs) {
    const double f = static_cast<double>(positionMs) / static_cast<double>(std::max<std::int64_t>(durationMs, 1));
    return std::clamp(f, 0.0, 1.0);
}

}  // namespace apollo::ui::player
