// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/emission.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace apollo::aligner {

void logSoftmax(Emission& emission) {
    for (std::size_t t = 0; t < emission.frames; ++t) {
        const std::span row(emission.values.data() + t * emission.classes, emission.classes);
        const float top = *std::ranges::max_element(row);
        double sum = 0;
        for (const float x : row) sum += std::exp(static_cast<double>(x - top));
        const auto shift = static_cast<float>(std::log(sum)) + top;
        for (float& x : row) x -= shift;
    }
}

Emission computeEmission(std::span<const float> audio, bool normalise, const AcousticNetwork& network,
                         const std::function<void()>& beforeChunk, EmissionChunks sizes) {
    Emission all;
    for (std::size_t start = 0; start < audio.size(); start += sizes.chunk) {
        if (beforeChunk) beforeChunk();
        const std::size_t lo = start > sizes.context ? start - sizes.context : 0;
        const std::size_t hi = std::min(audio.size(), start + sizes.chunk + sizes.context);
        std::vector<float> clip(audio.begin() + static_cast<std::ptrdiff_t>(lo),
                                audio.begin() + static_cast<std::ptrdiff_t>(hi));
        if (clip.size() < sizes.minimum) clip.resize(sizes.minimum, 0.0f);
        if (normalise) {
            double sum = 0;
            for (const float x : clip) sum += x;
            const double mean = sum / static_cast<double>(clip.size());
            double squares = 0;
            for (const float x : clip) squares += (x - mean) * (x - mean);
            const double std = std::sqrt(squares / static_cast<double>(clip.size() - 1)) + 1e-7;
            for (float& x : clip) x = static_cast<float>((x - mean) / std);
        }
        Emission part = network(clip);
        if (all.classes != 0 && part.classes != all.classes) throw std::runtime_error("class count changed");
        all.classes = part.classes;
        logSoftmax(part);

        const std::size_t skip = (start - lo) / sizes.stride;
        const std::size_t own = std::min(sizes.chunk, audio.size() - start);
        const std::size_t keep = (own + sizes.stride - 1) / sizes.stride;
        const std::size_t first = std::min(skip, part.frames);
        const std::size_t last = std::min(skip + keep, part.frames);
        all.values.insert(all.values.end(), part.values.begin() + static_cast<std::ptrdiff_t>(first * part.classes),
                          part.values.begin() + static_cast<std::ptrdiff_t>(last * part.classes));
        all.frames += last - first;
    }
    return all;
}

}  // namespace apollo::aligner
