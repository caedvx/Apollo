// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <chrono>
#include <filesystem>

#include "apollo/aligner/align_job.hpp"

namespace apollo::aligner {

/// Runs tools/word-align (`nice -n 15 <tool> <script> --audio A --lyrics IN --lang L --out OUT`) in a temp
/// directory: the lyrics go in as JSON, the timed words and their scores come back as JSON. Blocking; a stopped
/// job (see services cancel.hpp) kills the tool and throws ApiError("Cancelled").
class ToolAligner : public Aligner {
public:
    ToolAligner(std::filesystem::path tool, std::filesystem::path script,
                  std::chrono::milliseconds timeout = std::chrono::minutes(10));

    AlignOutput align(const std::filesystem::path& audio, const Lyrics& lyrics, const std::string& language) override;

private:
    std::filesystem::path tool_;
    std::filesystem::path script_;
    std::chrono::milliseconds timeout_;
};

/// The tool's input: `{"synced":..,"lines":[{"startMs":..|null,"text":..}]}`.
std::string alignerInput(const Lyrics& lyrics);
/// The tool's output, always synced, with every line's words (an empty list when the line had none). Throws
/// AlignFailed when it is not the expected shape.
AlignOutput parseAlignerOutput(const std::string& text);

}  // namespace apollo::aligner
