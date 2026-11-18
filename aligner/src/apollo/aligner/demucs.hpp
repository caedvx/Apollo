// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <functional>
#include <span>
#include <vector>

#include "apollo/aligner/audio.hpp"
#include "apollo/aligner/stft.hpp"

namespace apollo::aligner {

/// The fixed sizes the separation network was exported with (htdemucs.json next to the model).
struct DemucsShape {
    int rate = 44100;
    int channels = 2;
    /// Samples per segment (7.8 s).
    std::size_t segment = 343980;
    std::size_t nfft = 4096;
    std::size_t hop = 1024;

    std::size_t bins() const { return nfft / 2; }
    std::size_t frames() const { return (segment + hop - 1) / hop; }
    /// Floats in a spectrogram tensor: (channel, real/imaginary) x bins x frames.
    std::size_t specSize() const { return static_cast<std::size_t>(channels) * 2 * bins() * frames(); }
};

/// The network's vocal estimate for one segment: a spectrogram in the input's layout and a waveform
/// (channels x segment), which add up once the spectrogram is turned back into sound.
struct DemucsOutput {
    std::vector<float> spec;
    std::vector<float> wave;
};

/// Runs the network on one segment: the planar stereo mix (channels x segment) and its demucsSpectrogram().
using DemucsNetwork = std::function<DemucsOutput(std::span<const float> mix, std::span<const float> spec)>;

/// The network's frequency-branch input for one planar segment: each channel mirrored by 1.5 hops at the start
/// and padded to whole hops at the end, transformed, with the Nyquist bin and two frames at each side dropped.
std::vector<float> demucsSpectrogram(std::span<const float> mix, const DemucsShape& shape, const Stft& stft);

/// The inverse of demucsSpectrogram(): planar channels x segment samples.
std::vector<float> demucsWaveform(std::span<const float> spec, const DemucsShape& shape, const Stft& stft);

/// The vocals of a whole song, mono, at the input rate. The song is normalised by the mean and standard deviation
/// of its mono mix, cut into segments overlapping by a quarter, and the segment outputs are cross-faded with
/// triangular weights. `beforeSegment` runs before each one (a place to stop early).
std::vector<float> separateVocals(const PlanarAudio& song, const DemucsShape& shape, const DemucsNetwork& network,
                                  const std::function<void()>& beforeSegment = {});

}  // namespace apollo::aligner
