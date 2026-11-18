// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/demucs.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace apollo::aligner {

std::vector<float> demucsSpectrogram(std::span<const float> mix, const DemucsShape& shape, const Stft& stft) {
    const std::size_t frames = shape.frames();
    const std::size_t pad = shape.hop / 2 * 3;
    const std::size_t bins = shape.bins();
    std::vector<float> out(shape.specSize());
    for (int c = 0; c < shape.channels; ++c) {
        const auto channel = mix.subspan(static_cast<std::size_t>(c) * shape.segment, shape.segment);
        const std::vector<float> padded = reflectPad(channel, pad, pad + frames * shape.hop - shape.segment);
        const Spectrogram z = stft.forward(padded);
        float* re = out.data() + (2 * static_cast<std::size_t>(c)) * bins * frames;
        float* im = re + bins * frames;
        for (std::size_t k = 0; k < bins; ++k) {
            for (std::size_t t = 0; t < frames; ++t) {
                re[k * frames + t] = z.at(k, t + 2).real();
                im[k * frames + t] = z.at(k, t + 2).imag();
            }
        }
    }
    return out;
}

std::vector<float> demucsWaveform(std::span<const float> spec, const DemucsShape& shape, const Stft& stft) {
    const std::size_t frames = shape.frames();
    const std::size_t pad = shape.hop / 2 * 3;
    const std::size_t bins = shape.bins();
    std::vector<float> out(static_cast<std::size_t>(shape.channels) * shape.segment);
    for (int c = 0; c < shape.channels; ++c) {
        const float* re = spec.data() + (2 * static_cast<std::size_t>(c)) * bins * frames;
        const float* im = re + bins * frames;
        // Back to the transform's full shape: a zero Nyquist bin and two empty frames at each side.
        Spectrogram z{bins + 1, frames + 4, {}};
        z.values.assign(z.bins * z.frames, {0.0f, 0.0f});
        for (std::size_t k = 0; k < bins; ++k) {
            for (std::size_t t = 0; t < frames; ++t) z.at(k, t + 2) = {re[k * frames + t], im[k * frames + t]};
        }
        const std::vector<float> wave = stft.inverse(z, frames * shape.hop + 2 * pad);
        std::copy_n(wave.begin() + static_cast<std::ptrdiff_t>(pad), shape.segment,
                    out.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(c) * shape.segment));
    }
    return out;
}

std::vector<float> separateVocals(const PlanarAudio& song, const DemucsShape& shape, const DemucsNetwork& network,
                                  const std::function<void()>& beforeSegment) {
    if (song.channels != shape.channels || song.rate != shape.rate) throw std::invalid_argument("wrong audio format");
    const std::size_t length = song.frames;
    const std::size_t channels = static_cast<std::size_t>(shape.channels);
    const std::size_t segment = shape.segment;

    // Normalise by the mono mix's mean and (sample) standard deviation, as the network was trained.
    double sum = 0;
    for (std::size_t i = 0; i < length; ++i) {
        for (int c = 0; c < shape.channels; ++c) sum += song.channel(c)[i];
    }
    const double mean = sum / static_cast<double>(length * channels);
    double squares = 0;
    for (std::size_t i = 0; i < length; ++i) {
        double mono = 0;
        for (int c = 0; c < shape.channels; ++c) mono += song.channel(c)[i];
        mono = mono / static_cast<double>(channels) - mean;
        squares += mono * mono;
    }
    const double std = std::sqrt(squares / static_cast<double>(std::max<std::size_t>(length, 2) - 1)) + 1e-8;

    // Triangle weights, highest mid-segment, so overlapping segments cross-fade.
    std::vector<float> weight(segment);
    const std::size_t half = segment / 2;
    for (std::size_t i = 0; i < segment; ++i) {
        weight[i] = static_cast<float>(i < half ? i + 1 : segment - i) / static_cast<float>(half);
    }

    const Stft stft(shape.nfft, shape.hop);
    const std::size_t stride = static_cast<std::size_t>(0.75 * static_cast<double>(segment));
    std::vector<float> out(channels * length, 0.0f);
    std::vector<float> total(length, 0.0f);
    std::vector<float> mix(channels * segment);
    for (std::size_t offset = 0; offset < length; offset += stride) {
        if (beforeSegment) beforeSegment();
        // The last segment is short: it is centred in a full one, with real audio around it where there is any.
        const std::size_t chunk = std::min(segment, length - offset);
        const std::size_t delta = segment - chunk;
        const auto start = static_cast<std::ptrdiff_t>(offset) - static_cast<std::ptrdiff_t>(delta / 2);
        for (std::size_t c = 0; c < channels; ++c) {
            const auto source = song.channel(static_cast<int>(c));
            for (std::size_t i = 0; i < segment; ++i) {
                const std::ptrdiff_t at = start + static_cast<std::ptrdiff_t>(i);
                const bool inside = at >= 0 && at < static_cast<std::ptrdiff_t>(length);
                mix[c * segment + i] =
                    inside ? static_cast<float>((source[static_cast<std::size_t>(at)] - mean) / std) : 0.0f;
            }
        }
        const DemucsOutput result = network(mix, demucsSpectrogram(mix, shape, stft));
        if (result.spec.size() != shape.specSize() || result.wave.size() != channels * segment) {
            throw std::runtime_error("separation network returned the wrong shape");
        }
        const std::vector<float> fromSpec = demucsWaveform(result.spec, shape, stft);
        for (std::size_t c = 0; c < channels; ++c) {
            for (std::size_t i = 0; i < chunk; ++i) {
                const std::size_t from = c * segment + delta / 2 + i;
                out[c * length + offset + i] += weight[i] * (fromSpec[from] + result.wave[from]);
            }
        }
        for (std::size_t i = 0; i < chunk; ++i) total[offset + i] += weight[i];
    }

    std::vector<float> vocals(length);
    for (std::size_t i = 0; i < length; ++i) {
        double mono = 0;
        for (std::size_t c = 0; c < channels; ++c) mono += (out[c * length + i] / total[i]) * std + mean;
        vocals[i] = static_cast<float>(mono / static_cast<double>(channels));
    }
    return vocals;
}

}  // namespace apollo::aligner
