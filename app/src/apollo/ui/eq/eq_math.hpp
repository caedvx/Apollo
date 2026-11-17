// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointF>
#include <QString>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "apollo/eq/eq_profile.hpp"

// The Equalizer screen's arithmetic (EqScreen), kept apart from the items so tests need no window.
namespace apollo::ui::eq_math {

/// The graph shows ±15 dB.
inline constexpr double GAIN_RANGE = 15.0;
/// the old app's sampleRate fallback when nothing is playing.
inline constexpr int DEFAULT_RATE = 48'000;

/// Log frequency axis: 20 Hz at x = 0, 20 kHz at x = w (three decades).
double freqToX(double freq, double w);
/// The inverse, clamped to 20 Hz..20 kHz.
double xToFreq(double x, double w);
/// +15 dB at the top, 0 dB in the middle, -15 dB at the bottom.
double gainToY(double gainDb, double h);
/// The inverse, clamped to ±15 dB.
double yToGain(double y, double h);

/// The response curve in item coordinates; values beyond ±30 dB are held there (EqGraph's coerceIn).
std::vector<QPointF> curvePoints(std::span<const double> freqs, std::span<const double> db, double w, double h);

/// "Output: <this>" from a PulseAudio sink id: after the first ':', without "alsa_output." and from "-00" on.
QString outputLabel(const std::optional<std::string>& outputId);

/// One decimal, rounded half up as the old app's roundToInt: -7.15 -> "-7.1", 3 -> "3.0".
QString oneDecimal(double value);

/// The name an import gets: the typed one, else the export's first line (40 characters at most).
QString importName(const QString& typed, const QString& body);

/// The type chip's click: Peak -> Low shelf -> High shelf -> Peak; a shelf keeps Q at 10 or less.
EqFilter nextType(const EqFilter& filter);

/// What the number boxes accept (FilterRow): out-of-range entries are pulled into range.
EqFilter withFc(EqFilter filter, double fc);
EqFilter withGain(EqFilter filter, double gainDb);
EqFilter withQ(EqFilter filter, double q);

/// A dragged handle at (x, y): whole hertz and a tenth of a dB.
EqFilter dragged(EqFilter filter, double x, double y, double w, double h);

/// The filter a new row starts with: a 1 kHz peak at 0 dB, Q 1.
EqFilter newFilter();

}  // namespace apollo::ui::eq_math
