// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/ctc.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace apollo::aligner {

CtcPath forcedAlign(Emission::View emission, std::span<const int> targets, int blank) {
    // States alternate blank, label, blank, ... : state s is a label when odd, targets[s / 2].
    const auto T = static_cast<long>(emission.extent(0));
    const auto L = static_cast<long>(targets.size());
    const long S = 2 * L + 1;
    if (L == 0) throw std::invalid_argument("no targets");
    long repeats = 0;
    for (long i = 1; i < L; ++i) repeats += targets[i] == targets[i - 1] ? 1 : 0;
    if (T < L + repeats) throw std::invalid_argument("too few frames");

    const auto label = [&](long state) { return state % 2 == 0 ? blank : targets[state / 2]; };
    const auto differs = [&](long a, long b) { return b >= L || targets[a] != targets[b]; };
    constexpr float NONE = -std::numeric_limits<float>::infinity();

    // Two rows of path scores (this frame, last frame) and one back-step per frame and state: 0 stay, 1 from the
    // previous state, 2 skipping a blank.
    std::vector<float> alpha(2 * S, NONE);
    std::vector<std::int8_t> back(static_cast<std::size_t>(T * S), -1);

    // Only states that can still reach the end in time (start) and that are reachable already (end) are scored.
    long start = T - (L + repeats) > 0 ? 0 : 1;
    long end = S == 1 ? 1 : 2;
    for (long s = start; s < end; ++s) alpha[s] = emission[0, static_cast<std::size_t>(label(s))];

    for (long t = 1; t < T; ++t) {
        if (T - t <= L + repeats) {
            if (start % 2 == 1 && differs(start / 2, start / 2 + 1)) ++start;
            ++start;
        }
        if (t <= L + repeats) {
            if (end % 2 == 0 && end < 2 * L && differs(end / 2 - 1, end / 2)) ++end;
            ++end;
        }
        float* now = alpha.data() + (t % 2) * S;
        const float* before = alpha.data() + ((t - 1) % 2) * S;
        std::int8_t* step = back.data() + t * S;
        std::fill(now, now + S, NONE);

        long from = start;
        if (start == 0) {
            now[0] = before[0] + emission[t, static_cast<std::size_t>(blank)];
            step[0] = 0;
            from = 1;
        }
        for (long s = from; s < end; ++s) {
            const float stay = before[s];
            const float next = before[s - 1];
            const float skip = (s % 2 == 1 && s != 1 && targets[s / 2] != targets[s / 2 - 1]) ? before[s - 2] : NONE;
            float best = stay;
            std::int8_t move = 0;
            if (skip > next && skip > stay) {
                best = skip;
                move = 2;
            } else if (next > stay && next > skip) {
                best = next;
                move = 1;
            }
            now[s] = best + emission[t, static_cast<std::size_t>(label(s))];
            step[s] = move;
        }
    }

    const float* last = alpha.data() + ((T - 1) % 2) * S;
    long state = last[S - 1] > last[S - 2] ? S - 1 : S - 2;
    CtcPath path;
    path.labels.resize(static_cast<std::size_t>(T));
    path.logProbs.resize(static_cast<std::size_t>(T));
    for (long t = T - 1; t >= 0; --t) {
        const int l = label(state);
        path.labels[t] = l;
        path.logProbs[t] = emission[t, static_cast<std::size_t>(l)];
        state -= back[t * S + state];
    }
    return path;
}

std::vector<TokenSpan> mergeTokens(const CtcPath& path, int blank) {
    std::vector<TokenSpan> spans;
    const auto n = static_cast<int>(path.labels.size());
    int start = 0;
    for (int t = 1; t <= n; ++t) {
        if (t < n && path.labels[t] == path.labels[start]) continue;
        if (path.labels[start] != blank) {
            float sum = 0.0f;
            for (int k = start; k < t; ++k) sum += std::exp(path.logProbs[k]);
            spans.push_back(TokenSpan{path.labels[start], start, t, sum / static_cast<float>(t - start)});
        }
        start = t;
    }
    return spans;
}

}  // namespace apollo::aligner
