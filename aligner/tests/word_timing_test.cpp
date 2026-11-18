// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>
#include <vector>

#include "apollo/aligner/word_timing.hpp"

using namespace apollo;
using namespace apollo::aligner;

namespace {

// blank 0, then a, b, ё, '
const Vocabulary VOCAB{{{U'a', 1}, {U'b', 2}, {U'ё', 3}, {U'\'', 4}}, 0};

/// `frames` frames over 5 classes where every frame is blank except the listed (frame, class) peaks.
Emission peaks(std::size_t frames, std::vector<std::pair<std::size_t, int>> marks) {
    Emission e{frames, 5, std::vector<float>(frames * 5, std::log(0.01f))};
    for (std::size_t t = 0; t < frames; ++t) e.values[t * 5] = std::log(0.96f);
    for (const auto [t, c] : marks) {
        e.values[t * 5] = std::log(0.01f);
        e.values[t * 5 + static_cast<std::size_t>(c)] = std::log(0.96f);
    }
    return e;
}

TimedWord word(std::int64_t start, std::int64_t end, std::string text = "w") { return {start, end, text, 0.5f}; }

}  // namespace

TEST_CASE("words split on any Unicode whitespace", "[aligner][words]") {
    REQUIRE(splitWords("  Hello\tthere you all \n") == std::vector<std::string>{"Hello", "there", "you", "all"});
    REQUIRE(splitWords(" \t ").empty());
    REQUIRE(splitWords("Привет,  мир") == std::vector<std::string>{"Привет,", "мир"});
}

TEST_CASE("a word becomes the model classes that spell it", "[aligner][words]") {
    REQUIRE(wordTargets("Ab,", VOCAB) == std::vector{1, 2});
    REQUIRE(wordTargets("b’a‘", VOCAB) == std::vector{2, 4, 1, 4});
    REQUIRE(wordTargets("—", VOCAB).empty());
    // NFC first, so an accent stored as a separate combining mark can't sneak a bare "a" through.
    REQUIRE(wordTargets("áb", VOCAB) == std::vector{2});
    // ё is kept when the model knows it, and folded to е otherwise.
    REQUIRE(wordTargets("Ё", VOCAB) == std::vector{3});
    const Vocabulary plainE{{{U'е', 7}}, 0};
    REQUIRE(wordTargets("ёЁе", plainE) == std::vector{7, 7, 7});
}

TEST_CASE("a pass times each word from its tokens' frames", "[aligner][words]") {
    // 100 frames over 2000 ms: 20 ms per frame.
    const Emission e = peaks(100, {{10, 1}, {11, 1}, {12, 2}, {40, 2}, {41, 1}});
    const Lyrics lyrics{true, {LyricLine{0, "ab", std::nullopt}, LyricLine{700, "", std::nullopt},
                               LyricLine{750, "ba —", std::nullopt}}};
    for (const bool whole : {true, false}) {
        const TimedLyrics timed = alignPass(e, 2000, lyrics, VOCAB, whole);
        REQUIRE(timed.size() == 3);
        REQUIRE(timed[0].words.size() == 1);
        REQUIRE(timed[0].words[0].startMs == 200);
        REQUIRE(timed[0].words[0].endMs == 260);
        REQUIRE(timed[0].words[0].score == Catch::Approx(0.96).margin(0.001));
        REQUIRE(timed[1].words.empty());
        REQUIRE(timed[2].words[0] == TimedWord{800, 840, "ba", timed[2].words[0].score});
        // Nothing to spell: the word sits at the cursor with score 0.
        REQUIRE(timed[2].words[1] == TimedWord{840, 840, "—", 0.0f});
        if (!whole) REQUIRE(timed[2].startMs == 750);
    }
    // The whole-song pass of synced lyrics still reports the synced starts only in the windowed pass.
    REQUIRE(alignPass(e, 2000, lyrics, VOCAB, true)[2].startMs == 800);
}

TEST_CASE("a pass that can't fit the words leaves them at the cursor", "[aligner][words]") {
    const Emission e = peaks(10, {});
    const Lyrics lyrics{false, {LyricLine{std::nullopt, "abababab abababab", std::nullopt}}};
    const TimedLyrics timed = alignPass(e, 200, lyrics, VOCAB, true);
    REQUIRE(timed[0].words == std::vector{TimedWord{0, 0, "abababab", 0.0f}, TimedWord{0, 0, "abababab", 0.0f}});
}

TEST_CASE("hybrid keeps whole-song lines near their LRC time and takes windowed ones otherwise",
          "[aligner][hybrid]") {
    const Lyrics lyrics{true,
                        {LyricLine{10000, "a b", std::nullopt}, LyricLine{20000, "c", std::nullopt},
                         LyricLine{30000, "", std::nullopt}, LyricLine{40000, "d", std::nullopt}}};
    const TimedLyrics whole{{0, "a b", {word(8600, 9000, "a"), word(9100, 9500, "b")}},
                            {0, "c", {word(31000, 31600, "c")}},
                            {0, "", {}},
                            {0, "d", {word(90000, 90400, "d")}}};
    const TimedLyrics windowed{{10000, "a b", {word(10100, 10400, "a"), word(10500, 10800, "b")}},
                               {20000, "c", {word(20100, 20500, "c")}},
                               {30000, "", {}},
                               {40000, "d", {word(40100, 40400, "d")}}};
    const TimedLyrics h = hybrid(whole, windowed, lyrics);
    // Line 0 starts 1.4 s early: within 1.5 s, so the whole-song words stay.
    REQUIRE(h[0].words == whole[0].words);
    // Line 1 ends 31.6 s, past the next line (30 s) + 1.5 s: windowed.
    REQUIRE(h[1].words == windowed[1].words);
    // The last line may end anywhere after its start.
    REQUIRE(h[3].words == whole[3].words);
    REQUIRE(h[0].startMs == 10000);

    TimedLyrics early = whole;
    early[0].words[0].startMs = 8499;
    REQUIRE(hybrid(early, windowed, lyrics)[0].words == windowed[0].words);
}

TEST_CASE("hybrid keeps word times in order across swapped lines", "[aligner][hybrid]") {
    const Lyrics lyrics{true, {LyricLine{1000, "a", std::nullopt}, LyricLine{2000, "b c", std::nullopt}}};
    const TimedLyrics whole{{0, "a", {word(2400, 3000)}}, {0, "b c", {word(400, 500), word(600, 700)}}};
    const TimedLyrics windowed{{1000, "a", {word(1100, 1200)}},
                               {2000, "b c", {word(2100, 2200), word(2300, 2350)}}};
    const TimedLyrics h = hybrid(whole, windowed, lyrics);
    // Line 0 keeps 2400-3000; line 1 starts too early, is windowed and must not start before 3000.
    REQUIRE(h[0].words[0].endMs == 3000);
    REQUIRE(h[1].words[0].startMs == 3000);
    REQUIRE(h[1].words[0].endMs == 3000);
    REQUIRE(h[1].words[1].startMs == 3000);
    REQUIRE(h[1].words[1].endMs == 3000);
}

TEST_CASE("loudness is relative to the 95th percentile", "[aligner][ends]") {
    std::vector<float> audio(320 * 20, 0.0f);
    for (std::size_t i = 0; i < 320 * 10; ++i) audio[i] = (i % 2 == 0) ? 0.5f : -0.5f;
    for (std::size_t i = 320 * 10; i < 320 * 20; ++i) audio[i] = (i % 2 == 0) ? 0.005f : -0.005f;
    const std::vector<float> db = loudnessDb(audio);
    REQUIRE(db.size() == 20);
    REQUIRE(db[0] == Catch::Approx(0.0).margin(1e-4));
    REQUIRE(db[15] == Catch::Approx(-40.0).margin(1e-3));
    REQUIRE(loudnessDb(std::vector<float>(100, 1.0f)).empty());
}

TEST_CASE("word ends follow the voice", "[aligner][ends]") {
    // 20 ms frames: voiced from 0 to 500 ms, silent after.
    std::vector<float> db(200, -60.0f);
    for (int f = 0; f < 25; ++f) db[f] = -10.0f;

    SECTION("a close next word in the same line takes over the end") {
        TimedLyrics t{{0, "", {word(0, 100), word(200, 300)}}};
        extendEnds(t, db);
        REQUIRE(t[0].words[0].endMs == 200);
    }
    SECTION("but not across lines: the end follows the voice instead") {
        TimedLyrics t{{0, "", {word(0, 100)}}, {0, "", {word(200, 300)}}};
        extendEnds(t, db);
        REQUIRE(t[0].words[0].endMs == 200);
        REQUIRE(t[1].words[0].endMs == 500);
    }
    SECTION("a far next word: extend while voiced") {
        TimedLyrics t{{0, "", {word(0, 100)}}, {0, "", {word(1000, 1100)}}};
        extendEnds(t, db);
        REQUIRE(t[0].words[0].endMs == 500);
    }
    SECTION("never past the next word") {
        TimedLyrics t{{0, "", {word(0, 100), word(330, 400)}}};
        extendEnds(t, db);
        REQUIRE(t[0].words[0].endMs == 320);
        REQUIRE(t[0].words[1].endMs == 500);
    }
    SECTION("never shorter, even in silence") {
        TimedLyrics t{{0, "", {word(600, 730)}}};
        extendEnds(t, db);
        REQUIRE(t[0].words[0].endMs == 730);
    }
    SECTION("at most 3 s past a word's start, or past a line's last word's end") {
        std::vector<float> loud(1000, 0.0f);
        TimedLyrics t{{0, "", {word(0, 100), word(5000, 5100)}}, {0, "", {word(14000, 14100)}}};
        extendEnds(t, loud);
        REQUIRE(t[0].words[0].endMs == 3000);
        REQUIRE(t[0].words[1].endMs == 8100);
        REQUIRE(t[1].words[0].endMs == 17100);
        // The loudness frames end at 20 s, and so does the extension.
        TimedLyrics late{{0, "", {word(19990, 19995)}}};
        extendEnds(late, loud);
        REQUIRE(late[0].words[0].endMs == 20000);
    }
    SECTION("an overlapping next word leaves the end alone") {
        TimedLyrics t{{0, "", {word(0, 400)}}, {0, "", {word(300, 700)}}};
        extendEnds(t, db);
        REQUIRE(t[0].words[0].endMs == 400);
    }
}

TEST_CASE("timed words become the record's lyrics and scores", "[aligner][words]") {
    const TimedLyrics timed{{1000, "a b", {TimedWord{1000, 1200, "a", 0.9f}, TimedWord{1300, 1400, "b", 0.4f}}},
                            {5000, "", {}}};
    const AlignOutput out = toAlignOutput(timed);
    REQUIRE(out.lyrics.synced);
    REQUIRE(out.scores == std::vector{0.9f, 0.4f});
    REQUIRE(out.lyrics.lines[0] == LyricLine{1000, "a b", std::vector<Word>{{1000, 1200, "a"}, {1300, 1400, "b"}}});
    REQUIRE(out.lyrics.lines[1].words == std::vector<Word>{});
}

TEST_CASE("each pass and the result get voice-based ends: a held last word can reach 6 s", "[aligner][ends]") {
    // 1000 frames over 20 s, the word "ab" at 200-260 ms, and a voice that never stops.
    const Emission e = peaks(1000, {{10, 1}, {11, 1}, {12, 2}});
    std::vector<float> vocals(20 * 16000);
    for (std::size_t i = 0; i < vocals.size(); ++i) vocals[i] = i % 2 == 0 ? 0.5f : -0.5f;
    const Lyrics plain{false, {LyricLine{std::nullopt, "ab", std::nullopt}}};
    const TimedLyrics timed = timeWords(e, 20000, plain, VOCAB, vocals);
    REQUIRE(timed[0].words[0].startMs == 200);
    REQUIRE(timed[0].words[0].endMs == 6260);

    const Lyrics synced{true, {LyricLine{0, "ab", std::nullopt}, LyricLine{9000, "", std::nullopt}}};
    REQUIRE(timeWords(e, 20000, synced, VOCAB, vocals)[0].words[0].endMs == 6260);
}
