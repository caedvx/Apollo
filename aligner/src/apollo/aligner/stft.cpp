// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/stft.hpp"

#include <cmath>
#include <numbers>
#include <stdexcept>

#include <pocketfft_hdronly.h>

namespace apollo::aligner {

// pocketfft's real transform works in place on "halfcomplex" order: r0, r1, i1, r2, i2, ..., r(n/2) for even n.
struct Stft::Plan {
    explicit Plan(std::size_t n) : fft(n) {}
    pocketfft::detail::pocketfft_r<float> fft;
};

Stft::Stft(std::size_t nfft, std::size_t hop)
    : nfft_(nfft), hop_(hop), window_(nfft), plan_(std::make_unique<Plan>(nfft)) {
    if (nfft == 0 || nfft % 2 != 0 || hop == 0) throw std::invalid_argument("nfft must be even, hop positive");
    for (std::size_t n = 0; n < nfft; ++n) {
        window_[n] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(n) /
                                                             static_cast<double>(nfft)));
    }
}

Stft::~Stft() = default;

Spectrogram Stft::forward(std::span<const float> signal) const {
    const std::vector<float> padded = reflectPad(signal, nfft_ / 2, nfft_ / 2);
    Spectrogram out;
    out.bins = nfft_ / 2 + 1;
    out.frames = 1 + (padded.size() - nfft_) / hop_;
    out.values.resize(out.bins * out.frames);
    const float scale = 1.0f / std::sqrt(static_cast<float>(nfft_));
    std::vector<float> buffer(nfft_);
    for (std::size_t t = 0; t < out.frames; ++t) {
        for (std::size_t n = 0; n < nfft_; ++n) buffer[n] = padded[t * hop_ + n] * window_[n];
        plan_->fft.exec(buffer.data(), scale, true);
        out.at(0, t) = {buffer[0], 0.0f};
        for (std::size_t k = 1; k < nfft_ / 2; ++k) out.at(k, t) = {buffer[2 * k - 1], buffer[2 * k]};
        out.at(nfft_ / 2, t) = {buffer[nfft_ - 1], 0.0f};
    }
    return out;
}

std::vector<float> Stft::inverse(const Spectrogram& spectrogram, std::size_t length) const {
    if (spectrogram.bins != nfft_ / 2 + 1) throw std::invalid_argument("spectrogram has the wrong bin count");
    const std::size_t total = nfft_ + hop_ * (spectrogram.frames - 1);
    std::vector<float> sum(total, 0.0f);
    std::vector<float> envelope(total, 0.0f);
    const float scale = 1.0f / std::sqrt(static_cast<float>(nfft_));
    std::vector<float> buffer(nfft_);
    for (std::size_t t = 0; t < spectrogram.frames; ++t) {
        buffer[0] = spectrogram.at(0, t).real();
        for (std::size_t k = 1; k < nfft_ / 2; ++k) {
            buffer[2 * k - 1] = spectrogram.at(k, t).real();
            buffer[2 * k] = spectrogram.at(k, t).imag();
        }
        buffer[nfft_ - 1] = spectrogram.at(nfft_ / 2, t).real();
        plan_->fft.exec(buffer.data(), scale, false);
        for (std::size_t n = 0; n < nfft_; ++n) {
            sum[t * hop_ + n] += buffer[n] * window_[n];
            envelope[t * hop_ + n] += window_[n] * window_[n];
        }
    }
    std::vector<float> out(length, 0.0f);
    for (std::size_t i = 0; i < length && nfft_ / 2 + i < total; ++i) {
        const std::size_t at = nfft_ / 2 + i;
        out[i] = envelope[at] > 1e-11f ? sum[at] / envelope[at] : 0.0f;
    }
    return out;
}

std::vector<float> reflectPad(std::span<const float> signal, std::size_t left, std::size_t right) {
    const std::size_t n = signal.size();
    if (left >= n || right >= n) throw std::invalid_argument("reflection pad longer than the signal");
    std::vector<float> out;
    out.reserve(left + n + right);
    for (std::size_t i = left; i > 0; --i) out.push_back(signal[i]);
    out.insert(out.end(), signal.begin(), signal.end());
    for (std::size_t i = 1; i <= right; ++i) out.push_back(signal[n - 1 - i]);
    return out;
}

}  // namespace apollo::aligner
