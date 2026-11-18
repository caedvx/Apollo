// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <random>
#include <vector>

#include "apollo/aligner/demucs.hpp"
#include "apollo/aligner/emission.hpp"
#include "apollo/aligner/stft.hpp"

using namespace apollo::aligner;

namespace {

std::vector<float> noise(std::size_t n, unsigned seed = 1) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> uniform(-1.0f, 1.0f);
    std::vector<float> out(n);
    for (float& x : out) x = uniform(random);
    return out;
}

float maxDifference(std::span<const float> a, std::span<const float> b) {
    float worst = 0;
    for (std::size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::abs(a[i] - b[i]));
    return worst;
}

}  // namespace

TEST_CASE("reflection padding mirrors without repeating the edge", "[aligner][stft]") {
    const std::vector<float> x{1, 2, 3, 4};
    REQUIRE(reflectPad(x, 2, 3) == std::vector<float>{3, 2, 1, 2, 3, 4, 3, 2, 1});
    REQUIRE_THROWS(reflectPad(x, 4, 0));
}

TEST_CASE("STFT then inverse STFT gives the signal back", "[aligner][stft]") {
    const Stft stft(64, 16);
    const std::vector<float> x = noise(1000);
    const Spectrogram z = stft.forward(x);
    REQUIRE(z.bins == 33);
    REQUIRE(z.frames == 1000 / 16 + 1);
    REQUIRE(maxDifference(stft.inverse(z, x.size()), x) < 1e-5f);
}

TEST_CASE("STFT scaling: a sinusoid on a bin has magnitude window-sum / 2 / sqrt(nfft)", "[aligner][stft]") {
    const std::size_t n = 64;
    const Stft stft(n, 16);
    std::vector<float> x(512);
    for (std::size_t i = 0; i < x.size(); ++i) {
        x[i] = static_cast<float>(std::cos(2 * std::numbers::pi * 4.0 * static_cast<double>(i) / n));
    }
    const Spectrogram z = stft.forward(x);
    // The periodic Hann window sums to n / 2.
    REQUIRE(std::abs(z.at(4, 10)) == Catch::Approx(n / 2.0 / 2.0 / std::sqrt(64.0)).epsilon(1e-4));
    REQUIRE(std::abs(z.at(9, 10)) < 1e-4f);
}

TEST_CASE("the separator's spectrogram round-trips away from the segment edges", "[aligner][demucs]") {
    const DemucsShape shape{100, 2, 1000, 64, 16};
    const Stft stft(shape.nfft, shape.hop);
    std::vector<float> mix(2 * shape.segment);
    for (std::size_t i = 0; i < shape.segment; ++i) {
        mix[i] = static_cast<float>(std::sin(0.05 * static_cast<double>(i)));
        mix[shape.segment + i] = static_cast<float>(std::cos(0.11 * static_cast<double>(i)));
    }
    const std::vector<float> spec = demucsSpectrogram(mix, shape, stft);
    REQUIRE(spec.size() == shape.specSize());
    REQUIRE(shape.frames() == 63);
    const std::vector<float> back = demucsWaveform(spec, shape, stft);
    REQUIRE(back.size() == mix.size());
    for (std::size_t c = 0; c < 2; ++c) {
        const std::size_t from = c * shape.segment + 64;
        const std::size_t count = shape.segment - 128;
        REQUIRE(maxDifference(std::span(back).subspan(from, count), std::span(mix).subspan(from, count)) < 1e-3f);
    }
}

TEST_CASE("segments cross-fade back into the whole song", "[aligner][demucs]") {
    // A network that hears the vocals as the whole mix: the result must be the mono mix, through every
    // overlap and the centred last segment.
    const DemucsShape shape{100, 2, 1000, 64, 16};
    PlanarAudio song{100, 2, 2600, {}};
    song.samples = noise(2 * song.frames, 3);
    for (float& x : song.channel(1)) x = x * 0.5f + 0.25f;
    int segments = 0;
    const DemucsNetwork echo = [&](std::span<const float> mix, std::span<const float> spec) {
        ++segments;
        return DemucsOutput{std::vector<float>(spec.size(), 0.0f), std::vector<float>(mix.begin(), mix.end())};
    };
    const std::vector<float> vocals = separateVocals(song, shape, echo);
    REQUIRE(segments == 4);
    std::vector<float> mono(song.frames);
    for (std::size_t i = 0; i < song.frames; ++i) mono[i] = (song.channel(0)[i] + song.channel(1)[i]) / 2;
    REQUIRE(maxDifference(vocals, mono) < 1e-5f);
}

TEST_CASE("emission: chunks with context, only each chunk's own frames kept", "[aligner][emission]") {
    // Audio whose samples are their own index; the fake network reports, per 320-sample frame, the index of the
    // frame's first sample as the gap between its two logits.
    std::vector<float> audio(2500 * 320 + 77);
    for (std::size_t i = 0; i < audio.size(); ++i) audio[i] = static_cast<float>(i);
    const EmissionChunks sizes{1000 * 320, 50 * 320, 320, 400};
    const AcousticNetwork network = [](std::span<const float> clip) {
        const std::size_t frames = (clip.size() - 400) / 320 + 1;
        Emission e{frames, 2, std::vector<float>(frames * 2, 0.0f)};
        for (std::size_t t = 0; t < frames; ++t) e.values[t * 2 + 1] = -clip[t * 320];
        return e;
    };
    const Emission e = computeEmission(audio, false, network, {}, sizes);
    REQUIRE(e.classes == 2);
    REQUIRE(e.frames == 2499);
    for (std::size_t t = 0; t < e.frames; t += 7) {
        REQUIRE(e.values[t * 2] - e.values[t * 2 + 1] == Catch::Approx(static_cast<double>(t * 320)).margin(1.0));
    }
    // Rows are log-probabilities.
    REQUIRE(std::exp(e.values[0]) + std::exp(e.values[1]) == Catch::Approx(1.0));
}

TEST_CASE("emission: short audio is padded to the network's minimum, and normalised on request", "[aligner][emission]") {
    std::vector<float> seen;
    const AcousticNetwork network = [&](std::span<const float> clip) {
        seen.assign(clip.begin(), clip.end());
        return Emission{1, 3, {1, 2, 3}};
    };
    const Emission e = computeEmission(std::vector<float>{1, 3, 5}, true, network);
    REQUIRE(seen.size() == 400);
    double sum = 0;
    for (const float x : seen) sum += x;
    REQUIRE(sum == Catch::Approx(0.0).margin(1e-3));
    REQUIRE(e.frames == 1);
    REQUIRE(e.values[2] == Catch::Approx(-std::log(1 + std::exp(-1.0) + std::exp(-2.0))));
}
