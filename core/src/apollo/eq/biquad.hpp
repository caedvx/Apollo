// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <span>
#include <vector>

#include "apollo/eq/eq_profile.hpp"

namespace apollo {

struct BiquadCoeffs {
    double b0, b1, b2, a1, a2;
};

namespace biquad {

inline constexpr double NYQUIST_GUARD = 0.45;

/// RBJ cookbook coefficients normalised by a0; nullopt when the filter is disabled or sits at or above 0.45*fs.
std::optional<BiquadCoeffs> coeffs(const EqFilter& f, int sampleRate);
double magnitudeDb(const BiquadCoeffs& c, double freq, int sampleRate);
std::vector<double> responseDb(const EqChannel& channel, int sampleRate,
                               std::span<const double> freqs);
double autoPreampDb(const EqChannel& channel, int sampleRate);
std::vector<double> logFreqs(int points = 512);

}  // namespace biquad
}  // namespace apollo
