// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <mdspan>
#include <span>
#include <vector>

namespace apollo::aligner {

/// Per-frame log-probabilities of every output class: frames x classes, row-major.
struct Emission {
    std::size_t frames = 0;
    std::size_t classes = 0;
    std::vector<float> values;

    using View = std::mdspan<const float, std::dextents<std::size_t, 2>>;
    View view() const { return View(values.data(), frames, classes); }
};

/// The most likely CTC path that spells `targets` exactly, one label per frame.
struct CtcPath {
    std::vector<int> labels;
    /// The log-probability of each frame's label.
    std::vector<float> logProbs;
};

/// Viterbi forced alignment of `targets` (no blanks) against `emission`. On equal scores a state prefers staying,
/// then coming from the previous state, then skipping a blank; at the end the final blank beats the last label
/// only when strictly better. Throws std::invalid_argument when targets is empty or there are fewer
/// frames than the path needs (one per label plus one blank between each repeated pair).
CtcPath forcedAlign(Emission::View emission, std::span<const int> targets, int blank);

/// A run of frames with the same non-blank label.
struct TokenSpan {
    int token = 0;
    int start = 0;
    /// One past the last frame.
    int end = 0;
    /// Mean probability (not log) over the run.
    float score = 0.0f;
    bool operator==(const TokenSpan&) const = default;
};

/// Collapses a path into one span per emitted token; blanks separate tokens and are dropped.
std::vector<TokenSpan> mergeTokens(const CtcPath& path, int blank);

}  // namespace apollo::aligner
