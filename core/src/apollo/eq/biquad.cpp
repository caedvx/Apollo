// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/eq/biquad.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace apollo::biquad {

std::optional<BiquadCoeffs> coeffs(const EqFilter& f, int sampleRate) {
    if (!f.enabled || f.fc >= NYQUIST_GUARD * sampleRate) return std::nullopt;
    const double a = std::pow(10.0, f.gainDb / 40.0);
    const double w0 = 2.0 * std::numbers::pi * f.fc / sampleRate;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * f.q);
    const double s = 2.0 * std::sqrt(a) * alpha;
    std::array<double, 6> c{};
    switch (f.type) {
        case FilterType::Peak:
            c = {1 + alpha * a, -2 * cw, 1 - alpha * a, 1 + alpha / a, -2 * cw, 1 - alpha / a};
            break;
        case FilterType::LowShelf:
            c = {a * ((a + 1) - (a - 1) * cw + s),
                 2 * a * ((a - 1) - (a + 1) * cw),
                 a * ((a + 1) - (a - 1) * cw - s),
                 (a + 1) + (a - 1) * cw + s,
                 -2 * ((a - 1) + (a + 1) * cw),
                 (a + 1) + (a - 1) * cw - s};
            break;
        case FilterType::HighShelf:
            c = {a * ((a + 1) + (a - 1) * cw + s),
                 -2 * a * ((a - 1) + (a + 1) * cw),
                 a * ((a + 1) + (a - 1) * cw - s),
                 (a + 1) - (a - 1) * cw + s,
                 2 * ((a - 1) - (a + 1) * cw),
                 (a + 1) - (a - 1) * cw - s};
            break;
    }
    const double a0 = c[3];
    return BiquadCoeffs{c[0] / a0, c[1] / a0, c[2] / a0, c[4] / a0, c[5] / a0};
}

double magnitudeDb(const BiquadCoeffs& c, double freq, int sampleRate) {
    const double w = 2.0 * std::numbers::pi * freq / sampleRate;
    const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2 * w), s2 = std::sin(2 * w);
    const double nr = c.b0 + c.b1 * c1 + c.b2 * c2;
    const double ni = -(c.b1 * s1 + c.b2 * s2);
    const double dr = 1.0 + c.a1 * c1 + c.a2 * c2;
    const double di = -(c.a1 * s1 + c.a2 * s2);
    return 10.0 * std::log10((nr * nr + ni * ni) / (dr * dr + di * di));
}

std::vector<double> responseDb(const EqChannel& channel, int sampleRate,
                               std::span<const double> freqs) {
    std::vector<BiquadCoeffs> cs;
    for (const auto& f : channel.filters)
        if (auto c = coeffs(f, sampleRate)) cs.push_back(*c);
    std::vector<double> out;
    out.reserve(freqs.size());
    for (double freq : freqs) {
        double sum = 0.0;
        for (const auto& c : cs) sum += magnitudeDb(c, freq, sampleRate);
        out.push_back(channel.preampDb + sum);
    }
    return out;
}

double autoPreampDb(const EqChannel& channel, int sampleRate) {
    auto freqs = logFreqs(4096);
    for (const auto& f : channel.filters) freqs.push_back(f.fc);
    EqChannel flat{0.0, channel.filters};
    auto db = responseDb(flat, sampleRate, freqs);
    const double peak = *std::ranges::max_element(db);
    return peak > 0 ? -peak : 0.0;
}

std::vector<double> logFreqs(int points) {
    const double lo = std::log10(20.0);
    const double hi = std::log10(20000.0);
    std::vector<double> out(static_cast<std::size_t>(points));
    for (int i = 0; i < points; ++i)
        out[static_cast<std::size_t>(i)] = std::pow(10.0, lo + (hi - lo) * i / (points - 1));
    return out;
}

}  // namespace apollo::biquad
