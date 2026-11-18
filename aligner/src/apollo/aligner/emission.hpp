// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <functional>
#include <span>
#include <vector>

#include "apollo/aligner/ctc.hpp"

namespace apollo::aligner {

/// Raw class scores (logits) for a 16 kHz clip: frames x classes, one frame per 320 samples.
using AcousticNetwork = std::function<Emission(std::span<const float> audio)>;

struct EmissionChunks {
    std::size_t chunk = 30 * 16000;
    /// Audio added at both sides of a chunk so its edge frames hear their neighbours.
    std::size_t context = 16000;
    std::size_t stride = 320;
    /// The shortest clip the network accepts; shorter ones are padded with silence.
    std::size_t minimum = 400;
};

/// Log-probabilities for a whole song: the audio goes through the network in 30 s chunks with 1 s of context
/// on each side, and only each chunk's own frames are kept. `normalise` scales every chunk to zero mean and unit
/// variance first. `beforeChunk` runs before each chunk (a place to stop early).
Emission computeEmission(std::span<const float> audio, bool normalise, const AcousticNetwork& network,
                         const std::function<void()>& beforeChunk = {}, EmissionChunks sizes = {});

/// Turns each frame's logits into log-probabilities in place.
void logSoftmax(Emission& emission);

}  // namespace apollo::aligner
