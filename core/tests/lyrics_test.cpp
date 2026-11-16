// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "apollo/lyrics/lrc.hpp"
#include "apollo/lyrics/lyrics.hpp"

using namespace apollo;

TEST_CASE("parses_lrc_timestamps") {
    auto l = lrc::parse(
        "[ar: Lana]\n[00:19.53]Swinging in the backyard\n[00:21.6]Pull up in your fast car\n"
        "[01:02.003]Whistling my name\n");
    CHECK(l.synced);
    REQUIRE(l.lines.size() == 3);
    CHECK(l.lines[0].startMs == 19'530);
    CHECK(l.lines[1].startMs == 21'600);
    CHECK(l.lines[2].startMs == 62'003);
    CHECK(l.lines[0].text == "Swinging in the backyard");
}

TEST_CASE("plain_text_is_unsynced") {
    auto l = lrc::plain("line one\nline two");
    CHECK_FALSE(l.synced);
    REQUIRE(l.lines.size() == 2);
    CHECK(l.lines[0].text == "line one");
    CHECK(l.lines[1].text == "line two");
    CHECK_FALSE(l.lines[0].startMs.has_value());
}

TEST_CASE("current_line_follows_position") {
    auto l = lrc::parse("[00:10.00]a\n[00:20.00]b\n[00:30.00]c");
    CHECK(l.indexAt(5'000) == -1);
    CHECK(l.indexAt(10'000) == 0);
    CHECK(l.indexAt(29'999) == 1);
    CHECK(l.indexAt(90'000) == 2);
}

TEST_CASE("old_json_without_words_still_decodes") {
    auto j = nlohmann::json::parse(R"({"synced":true,"lines":[{"startMs":1000,"text":"a b"}]})");
    auto l = j.get<Lyrics>();
    CHECK_FALSE(l.lines[0].words.has_value());
    CHECK_FALSE(l.hasWords());
}

TEST_CASE("json_round_trip_matches_legacy_shape") {
    Lyrics l{false, {LyricLine{std::nullopt, "x", std::nullopt}}};
    nlohmann::json j = l;
    CHECK(j.dump() == R"({"lines":[{"startMs":null,"text":"x"}],"synced":false})");
    CHECK(j.get<Lyrics>() == l);

    Lyrics w{true, {LyricLine{1000, "a", std::vector<Word>{{1000, 1400, "a"}}}}};
    nlohmann::json jw = w;
    CHECK(jw["lines"][0]["words"][0]["endMs"] == 1400);
    CHECK(jw.get<Lyrics>() == w);

    auto missing = nlohmann::json::parse(R"({"synced":false,"lines":[{"text":"x","startMs":null,"words":null}]})");
    CHECK(missing.get<Lyrics>() == l);
}

TEST_CASE("parses_enhanced_word_tags") {
    auto l = lrc::parse("[00:12.00]<00:12.00>Hold <00:12.40>the <00:12.70>line<00:13.50>");
    CHECK(l.lines[0].text == "Hold the line");
    std::vector<Word> expected{{12'000, 12'400, "Hold"}, {12'400, 12'700, "the"}, {12'700, 13'500, "line"}};
    CHECK(l.lines[0].words == expected);
    CHECK(l.hasWords());
}

TEST_CASE("last_word_without_closing_tag_ends_at_next_line") {
    auto l = lrc::parse("[00:12.00]<00:12.00>Hold <00:12.40>on\n[00:15.00]<00:15.00>Next<00:15.50>");
    CHECK(l.lines[0].words->back() == Word{12'400, 15'000, "on"});
}

TEST_CASE("position_at_finds_word_and_progress") {
    Lyrics l{true, {LyricLine{1000, "a b", std::vector<Word>{{1000, 1400, "a"}, {1400, 2000, "b"}}}}};
    CHECK(l.positionAt(1200) == LyricPosition{0, 0, 0.5f});
    CHECK(l.positionAt(1999).word == 1);
    CHECK(l.positionAt(2500) == LyricPosition{0, 1, 1.0f});
    CHECK(l.positionAt(900).line == -1);
}

TEST_CASE("repeated_timestamps_keep_wordless_lines") {
    auto l = lrc::parse("[00:10.00][00:50.00]chorus");
    CHECK(l.lines.size() == 2);
    for (const auto& line : l.lines) CHECK_FALSE(line.words.has_value());
}

TEST_CASE("tokens_keep_punctuation_on_words") {
    std::vector<std::string> expected{"don't", "stop", "—", "(oh)", "rock'n'roll"};
    CHECK(tokens("don't stop — (oh) rock'n'roll") == expected);
}

TEST_CASE("lrc_without_stamps_is_empty_synced") {
    auto l = lrc::parse("just text");
    CHECK(l.synced);
    CHECK(l.lines.empty());
    CHECK(l.indexAt(5000) == -1);
}

TEST_CASE("lrc_stamp_grammar_edges") {
    CHECK(lrc::parse("[1234:00.00]x").lines.empty());
    CHECK(lrc::parse("[00:123.00]x").lines.empty());
    CHECK(lrc::parse("[00:12.3456]x").lines.empty());
    CHECK(lrc::parse("[00:12.]x").lines.empty());

    auto colon = lrc::parse("[00:12:34]x");
    REQUIRE(colon.lines.size() == 1);
    CHECK(colon.lines[0].startMs == 12'340);

    auto mid = lrc::parse("la la [00:12.34]hello");
    REQUIRE(mid.lines.size() == 1);
    CHECK(mid.lines[0].startMs == 12'340);
    CHECK(mid.lines[0].text == "hello");
}

TEST_CASE("json_with_absent_optional_keys_decodes") {
    Lyrics expected{false, {LyricLine{std::nullopt, "x", std::nullopt}}};
    auto j = nlohmann::json::parse(R"({"synced":false,"lines":[{"text":"x"}]})");
    CHECK(j.get<Lyrics>() == expected);
}
