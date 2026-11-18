// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

#include <nlohmann/json.hpp>

#include "aligner_test_support.hpp"
#include "apollo/aligner/onnx_aligner.hpp"

using namespace apollo;
using namespace apollo::aligner;
namespace fs = std::filesystem;

namespace {

double median(std::vector<double> values) {
    std::ranges::sort(values);
    const std::size_t n = values.size();
    return n % 2 ? values[n / 2] : (values[n / 2 - 1] + values[n / 2]) / 2;
}

double percentWithin(const std::vector<double>& values, double limit) {
    const auto close = std::ranges::count_if(values, [&](double d) { return d <= limit; });
    return 100.0 * static_cast<double>(close) / static_cast<double>(values.size());
}

nlohmann::json readJson(const fs::path& file) { return nlohmann::json::parse(services::readTextFile(file).value()); }

std::vector<float> readFloats(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::vector<float> values(fs::file_size(file) / sizeof(float));
    in.read(reinterpret_cast<char*>(values.data()), static_cast<std::streamsize>(values.size() * sizeof(float)));
    return values;
}

}  // namespace

// Runs the real models on songs and compares the words with reference timings. Hidden; needs
//   APOLLO_ALIGNER_MODELS  the model directory
//   APOLLO_ALIGNER_PARITY  a directory with, per song: <id>.audio (anything FFmpeg reads), <id>.record.json (a record
//                          whose lyrics are the source) and <id>.expected.json (the reference: {"lines":[{"words":
//                          [{"startMs","endMs","score"}]}]})
// Optional: APOLLO_ALIGNER_PARITY_VOCALS=1 starts from <id>.vocals (16 kHz mono float32) and <id>.ms (the song's
// length) instead of the audio, to compare the word timing alone; APOLLO_ALIGNER_PARITY_OUT=<dir> writes each
// result there as <id>.json, and the separated vocals as <id>.vocals.
TEST_CASE("the pipeline matches reference timings", "[.parity][aligner]") {
    const char* models = std::getenv("APOLLO_ALIGNER_MODELS");
    const char* dir = std::getenv("APOLLO_ALIGNER_PARITY");
    if (!models || !dir) SKIP("set APOLLO_ALIGNER_MODELS and APOLLO_ALIGNER_PARITY");
    const bool fromVocals = std::getenv("APOLLO_ALIGNER_PARITY_VOCALS") != nullptr;
    const char* outDir = std::getenv("APOLLO_ALIGNER_PARITY_OUT");

    OnnxAligner aligner{fs::path(models)};
    std::vector<double> starts;
    std::vector<double> ends;
    int songs = 0;
    int sameGate = 0;
    std::vector<fs::path> bases;
    for (const auto& entry : fs::directory_iterator(dir)) {
        const std::string name = entry.path().filename().string();
        if (name.ends_with(".record.json")) bases.push_back(fs::path(dir) / name.substr(0, name.size() - 12));
    }
    std::ranges::sort(bases);
    for (const fs::path& base : bases) {
        const std::string id = base.filename().string();
        const nlohmann::json record = readJson(base.string() + ".record.json");
        const nlohmann::json expected = readJson(base.string() + ".expected.json");
        Lyrics lyrics = record.at("lyrics").get<Lyrics>();
        for (LyricLine& line : lyrics.lines) line.words.reset();
        const std::string language = record.value("language", "en");

        const auto started = std::chrono::steady_clock::now();
        auto [vocals, audioMs] =
            fromVocals ? std::pair{readFloats(base.string() + ".vocals"),
                                   static_cast<std::int64_t>(std::stoll(services::readTextFile(base.string() + ".ms").value()))}
                       : aligner.vocals(base.string() + ".audio");
        const AlignOutput out = aligner.alignVocals(vocals, audioMs, lyrics, language);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started);
        if (outDir && !fromVocals) {
            std::ofstream raw(fs::path(outDir) / (id + ".vocals"), std::ios::binary);
            raw.write(reinterpret_cast<const char*>(vocals.data()),
                      static_cast<std::streamsize>(vocals.size() * sizeof(float)));
        }

        std::vector<double> songStarts;
        std::vector<double> songEnds;
        double referenceMean = 0;
        nlohmann::json dump = nlohmann::json::array();
        for (std::size_t l = 0; l < out.lyrics.lines.size(); ++l) {
            const nlohmann::json& reference = expected.at("lines").at(l).at("words");
            const std::vector<Word>& mine = *out.lyrics.lines[l].words;
            REQUIRE(mine.size() == reference.size());
            nlohmann::json line = nlohmann::json::array();
            for (std::size_t w = 0; w < mine.size(); ++w) {
                songStarts.push_back(
                    std::abs(static_cast<double>(mine[w].startMs - reference[w].at("startMs").get<std::int64_t>())));
                songEnds.push_back(
                    std::abs(static_cast<double>(mine[w].endMs - reference[w].at("endMs").get<std::int64_t>())));
                referenceMean += reference[w].at("score").get<double>();
                line.push_back({{"startMs", mine[w].startMs}, {"endMs", mine[w].endMs}, {"text", mine[w].text}});
            }
            dump.push_back({{"words", line}});
        }
        referenceMean /= static_cast<double>(std::max<std::size_t>(songStarts.size(), 1));
        double mean = 0;
        for (const float s : out.scores) mean += s;
        mean /= static_cast<double>(std::max<std::size_t>(out.scores.size(), 1));
        // The gate's mean-score half; both sides use the same 0.30 line.
        const bool ready = mean >= 0.30;
        const bool referenceReady = referenceMean >= 0.30;
        sameGate += ready == referenceReady ? 1 : 0;
        if (outDir) {
            services::writeFileAtomically(fs::path(outDir) / (id + ".json"), nlohmann::json{{"lines", dump}}.dump());
        }
        std::printf("%s: %zu words, median |start| %.0f ms, |end| %.0f ms, starts within 50/100 ms %.1f%%/%.1f%%, "
                    "ends within 100 ms %.1f%%, mean score %.3f vs %.3f (%s vs %s), %lld ms\n",
                    id.c_str(), songStarts.size(), median(songStarts), median(songEnds), percentWithin(songStarts, 50),
                    percentWithin(songStarts, 100), percentWithin(songEnds, 100), mean, referenceMean,
                    ready ? "ready" : "low", referenceReady ? "ready" : "low", static_cast<long long>(ms.count()));
        starts.insert(starts.end(), songStarts.begin(), songStarts.end());
        ends.insert(ends.end(), songEnds.begin(), songEnds.end());
        ++songs;
    }
    REQUIRE(songs > 0);
    std::printf("all %d songs, %zu words: median |start| %.0f ms, |end| %.0f ms, starts within 50/100 ms "
                "%.1f%%/%.1f%%, ends within 100 ms %.1f%%, same gate %d/%d\n",
                songs, starts.size(), median(starts), median(ends), percentWithin(starts, 50),
                percentWithin(starts, 100), percentWithin(ends, 100), sameGate, songs);
    CHECK(median(starts) <= 20);
    CHECK(percentWithin(starts, 100) >= 85);
    CHECK(sameGate == songs);
}
