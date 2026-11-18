// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <vector>

namespace apollo::aligner {

/// Float samples, one channel after the other (planar): channel c is samples[c * frames, (c + 1) * frames).
struct PlanarAudio {
    int rate = 0;
    int channels = 0;
    std::size_t frames = 0;
    std::vector<float> samples;

    std::span<float> channel(int c) { return std::span(samples).subspan(static_cast<std::size_t>(c) * frames, frames); }
    std::span<const float> channel(int c) const {
        return std::span(samples).subspan(static_cast<std::size_t>(c) * frames, frames);
    }
};

/// Decodes the first audio stream of `file` with FFmpeg, converted to `rate` and `channels` (mono is copied to
/// both sides, more channels are mixed down). Throws AlignFailed, "audio decoded to zero samples" when there is
/// no sound at all.
PlanarAudio decodeAudio(const std::filesystem::path& file, int rate, int channels);

/// Resamples one channel with libswresample; the result has ceil(size * to / from) samples.
std::vector<float> resample(std::span<const float> samples, int from, int to);

}  // namespace apollo::aligner
