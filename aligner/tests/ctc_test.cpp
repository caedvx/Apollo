// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <stdexcept>
#include <vector>

#include "apollo/aligner/ctc.hpp"

using namespace apollo::aligner;

namespace {

Emission emission(std::size_t classes, std::vector<float> values) {
    return Emission{values.size() / classes, classes, std::move(values)};
}

std::vector<int> align(const Emission& e, std::vector<int> targets, int blank = 0) {
    return forcedAlign(e.view(), targets, blank).labels;
}

}  // namespace

TEST_CASE("forced alignment follows the clear best path", "[aligner][ctc]") {
    // Classes: blank, a, b. Each frame strongly prefers one class.
    const Emission e = emission(3, {-5, -0.1f, -5, /**/ -0.1f, -5, -5, /**/ -5, -5, -0.1f});
    const CtcPath path = forcedAlign(e.view(), std::vector{1, 2}, 0);
    REQUIRE(path.labels == std::vector{1, 0, 2});
    REQUIRE(path.logProbs == std::vector{-0.1f, -0.1f, -0.1f});
}

TEST_CASE("a repeated label needs a blank between its copies", "[aligner][ctc]") {
    // Every frame prefers "a", but "aa" can only be spelled a, blank, a.
    const Emission e = emission(2, {-3, -0.1f, -3, -0.1f, -3, -0.1f});
    REQUIRE(align(e, {1, 1}) == std::vector{1, 0, 1});
    REQUIRE_THROWS_AS(align(emission(2, {-1, -1}), {1, 1}), std::invalid_argument);
    REQUIRE_THROWS_AS(align(e, {}), std::invalid_argument);
}

TEST_CASE("ties stay in the current state", "[aligner][ctc]") {
    // All frames equally likely: the path stays on "a" from the first frame to the last.
    REQUIRE(align(emission(2, std::vector<float>(8, -1.0f)), {1}) == std::vector{1, 1, 1, 1});
}

// The expected paths below come from a reference CTC forced aligner run on the same log-probabilities.
TEST_CASE("forced alignment matches the reference on small random cases", "[aligner][ctc]") {
    REQUIRE(align(emission(3, {-2.5f, -2.8f, -3.9f, -3.4f, -3.7f, -1.3f, -3.3f, -0.1f, -1.2f, -3.9f, -0.2f, -0.9f,
                               -3.2f, -2.3f, -1.8f, -3.0f, -1.4f, -0.8f}),
                  {1, 2, 1}) == std::vector{1, 2, 1, 1, 1, 1});
    REQUIRE(align(emission(3, {-1.7f, -0.2f, -0.4f, -4.0f, -2.5f, -0.9f, -1.2f, -3.2f, -3.7f, -3.3f, -3.0f, -0.2f,
                               -2.9f, -2.0f, -0.4f}),
                  {2, 2}) == std::vector{2, 2, 0, 2, 2});
    REQUIRE(align(emission(4, {-1.7f, -3.5f, -2.4f, -2.4f, -3.3f, -3.5f, -4.0f, -2.1f, -1.9f, -1.6f, -3.8f,
                               -0.8f, -3.9f, -2.6f, -0.2f, -2.8f, -1.8f, -3.1f, -0.1f, -1.3f, -3.7f, -4.0f,
                               -1.3f, -4.0f, -1.5f, -0.8f, -0.8f, -1.0f, -3.3f, -2.7f, -2.8f, -2.0f}),
                  {1, 3, 3, 2}) == std::vector{1, 3, 0, 3, 2, 2, 2, 2});
    REQUIRE(align(emission(4, {-2.0f, -1.7f, -0.1f, -3.8f, -3.1f, -2.9f, -0.8f, -1.9f, -2.5f, -3.3f, -2.8f, -2.5f,
                               -2.4f, -2.7f, -1.2f, -2.9f, -3.9f, -2.9f, -0.5f, -2.9f, -3.1f, -2.1f, -1.3f, -0.4f,
                               -2.1f, -3.1f, -3.7f, -0.2f}),
                  {3, 1}, 2) == std::vector{2, 2, 2, 2, 2, 3, 1});
}

TEST_CASE("merge_tokens makes one span per emitted token with its mean probability", "[aligner][ctc]") {
    const CtcPath path{{0, 1, 1, 0, 2, 0, 0, 2}, {-1, std::log(0.5f), std::log(0.7f), -1, std::log(0.9f), -1, -1, 0}};
    const std::vector<TokenSpan> spans = mergeTokens(path, 0);
    REQUIRE(spans.size() == 3);
    REQUIRE(spans[0].token == 1);
    REQUIRE(spans[0].start == 1);
    REQUIRE(spans[0].end == 3);
    REQUIRE(spans[0].score == Catch::Approx(0.6));
    REQUIRE(spans[1] == TokenSpan{2, 4, 5, spans[1].score});
    REQUIRE(spans[1].score == Catch::Approx(0.9));
    REQUIRE(spans[2] == TokenSpan{2, 7, 8, 1.0f});
}

TEST_CASE("merge_tokens with another blank id", "[aligner][ctc]") {
    const CtcPath path{{2, 2, 2, 2, 2, 3, 1}, {-0.1f, -0.1f, -0.1f, -0.1f, -0.1f, -0.4f, -3.1f}};
    const std::vector<TokenSpan> spans = mergeTokens(path, 2);
    REQUIRE(spans.size() == 2);
    REQUIRE(spans[0] == TokenSpan{3, 5, 6, spans[0].score});
    REQUIRE(spans[0].score == Catch::Approx(0.67032).epsilon(1e-5));
    REQUIRE(spans[1].score == Catch::Approx(0.045049).epsilon(1e-4));
    REQUIRE(mergeTokens(CtcPath{{0, 0}, {0, 0}}, 0).empty());
}
