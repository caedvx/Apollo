// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <complex>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace apollo::aligner {

/// A one-sided spectrogram, bin-major: the value for (bin, frame) is at bin * frames + frame.
struct Spectrogram {
    std::size_t bins = 0;
    std::size_t frames = 0;
    std::vector<std::complex<float>> values;

    std::complex<float>& at(std::size_t bin, std::size_t frame) { return values[bin * frames + frame]; }
    const std::complex<float>& at(std::size_t bin, std::size_t frame) const { return values[bin * frames + frame]; }
};

/// Short-time Fourier transform with a periodic Hann window as long as the FFT, frames centred on multiples of
/// `hop` (the signal is mirrored by nfft / 2 at both ends), and 1/sqrt(nfft) scaling both ways, so that
/// inverse(forward(x)) == x.
class Stft {
public:
    Stft(std::size_t nfft, std::size_t hop);
    ~Stft();
    Stft(const Stft&) = delete;
    Stft& operator=(const Stft&) = delete;

    /// nfft / 2 + 1 bins, signal.size() / hop + 1 frames. The signal must be longer than nfft / 2.
    Spectrogram forward(std::span<const float> signal) const;
    /// Overlap-adds the frames, divides by the summed squared window and returns `length` samples (zeros past
    /// the last frame).
    std::vector<float> inverse(const Spectrogram& spectrogram, std::size_t length) const;

    std::size_t nfft() const { return nfft_; }
    std::size_t hop() const { return hop_; }

private:
    struct Plan;
    std::size_t nfft_;
    std::size_t hop_;
    std::vector<float> window_;
    std::unique_ptr<Plan> plan_;
};

/// Mirrors `signal` at both ends without repeating the edge sample: [x2 x1 | x0 x1 x2 ... xn-1 | xn-2 xn-3].
/// Each pad must be shorter than the signal.
std::vector<float> reflectPad(std::span<const float> signal, std::size_t left, std::size_t right);

}  // namespace apollo::aligner
