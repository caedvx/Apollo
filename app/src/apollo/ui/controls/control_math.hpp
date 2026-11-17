// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <optional>

namespace apollo::ui::controls {

/// Where a press at `x` lands on a slider `width` wide, as 0..1 (clamped; 0 when the slider has no width).
double sliderValueAt(double x, double width);

/// What NumberBox shows for a value: rounded to two decimals, without trailing zeros ("1.5", "100", "0.25").
QString formatNumber(double value);

/// What NumberBox accepts: a finite number, with ',' taken as the decimal point. Anything else is no value.
std::optional<double> parseNumber(const QString& text);

}  // namespace apollo::ui::controls
