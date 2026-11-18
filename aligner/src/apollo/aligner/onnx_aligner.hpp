// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <memory>
#include <span>
#include <utility>
#include <vector>
#include <string>

#include "apollo/aligner/align_job.hpp"
#include "apollo/aligner/audio.hpp"
#include "apollo/aligner/word_timing.hpp"

namespace apollo::aligner {

/// Aligns in-process with ONNX Runtime, on the GPU (CUDA) when there is one, else on the CPU. Decodes the song,
/// separates the vocals, computes the acoustic model's emission, then times the words (word_timing.hpp).
///
/// `modelsDir` holds htdemucs.onnx/.json and wav2vec2-<language>.onnx/.json. Each model is loaded on first use
/// and kept; the GPU memory a run used beyond the weights is handed back after it. Blocking, one song at a time;
/// a stopped job (services cancel.hpp) throws ApiError("Cancelled") between segments.
class OnnxAligner : public Aligner {
public:
    explicit OnnxAligner(std::filesystem::path modelsDir);
    ~OnnxAligner() override;

    AlignOutput align(const std::filesystem::path& audio, const Lyrics& lyrics, const std::string& language) override;

    /// The first half of align(): the song's vocals, mono at 16 kHz, and its length in milliseconds.
    std::pair<std::vector<float>, std::int64_t> vocals(const std::filesystem::path& audio);
    /// The second half: word timings for vocals as vocals() returns them.
    AlignOutput alignVocals(std::span<const float> vocals16k, std::int64_t audioMs, const Lyrics& lyrics,
                            const std::string& language);

private:
    struct Models;
    std::unique_ptr<Models> models_;
};

}  // namespace apollo::aligner
