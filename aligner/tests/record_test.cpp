// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include "aligner_test_support.hpp"
#include "apollo/aligner/align_record.hpp"
#include "apollo/aligner/record_json.hpp"

using namespace apollo;
using namespace apollo::aligner;
using namespace apollo::test;

TEST_CASE("record files read and write back byte for byte", "[aligner][record]") {
    for (const char* name : {"record-ready.json", "record-rejected.json", "record-no-lyrics.json",
                             "record-unsupported.json"}) {
        INFO(name);
        const std::string golden = data(name);
        const auto record = parseRecord(golden);
        REQUIRE(record);
        REQUIRE(recordJson(*record, Defaults::Omit) == golden);
    }
}

TEST_CASE("API form spells out every field", "[aligner][record]") {
    const auto record = parseRecord(data("record-rejected.json"));
    REQUIRE(record);
    REQUIRE(wordsResponseJson("REJECTED", record) == data("words-rejected.json"));
    REQUIRE(wordsResponseJson("UNKNOWN", std::nullopt) == data("words-unknown.json"));
}

TEST_CASE("hand-authored words: lyrics written, language and score left out", "[aligner][record]") {
    const AlignRecord hand{.songId = "s\"1", .matchKey = "tag:adele|hello|295", .sourceHash = "h",
                           .status = AlignStatus::Ready,
                           .lyrics = Lyrics{false, {LyricLine{std::nullopt, "Hi\tthere", std::vector<Word>{}},
                                                    LyricLine{5, "", std::nullopt}}},
                           .version = 7, .alignVersion = 2};
    REQUIRE(recordJson(hand, Defaults::Omit) ==
            R"({"songId":"s\"1","matchKey":"tag:adele|hello|295","sourceHash":"h","status":"READY",)"
            R"("lyrics":{"synced":false,"lines":[{"startMs":null,"text":"Hi\tthere","words":[]},)"
            R"({"startMs":5,"text":""}]},"version":7,"alignVersion":2})");
    REQUIRE(recordJson(hand, Defaults::Include) ==
            R"({"songId":"s\"1","matchKey":"tag:adele|hello|295","sourceHash":"h","status":"READY",)"
            R"("lyrics":{"synced":false,"lines":[{"startMs":null,"text":"Hi\tthere","words":[]},)"
            R"({"startMs":5,"text":"","words":null}]},"language":null,"meanScore":null,"version":7,"alignVersion":2})");
    REQUIRE(parseRecord(recordJson(hand, Defaults::Omit)) == hand);
    REQUIRE(parseRecord(recordJson(hand, Defaults::Include)) == hand);
}

TEST_CASE("missing alignVersion reads as 0; broken records are skipped", "[aligner][record]") {
    const auto old = parseRecord(
        R"({"songId":"a","matchKey":"k","sourceHash":"h","status":"REJECTED","meanScore":0.1,"version":5,"extra":1})");
    REQUIRE(old);
    REQUIRE(old->alignVersion == 0);
    REQUIRE(old->meanScore == 0.1f);
    REQUIRE_FALSE(parseRecord(R"({"songId":"a","matchKey":"k","sourceHash":"h","status":"DONE","version":5})"));
    REQUIRE_FALSE(parseRecord(R"({"songId":"a","matchKey":"k","status":"READY","version":5})"));
    REQUIRE_FALSE(parseRecord("not json"));
}

TEST_CASE("floats are spelled with the shortest exact digits", "[aligner][record]") {
    REQUIRE(recordFloat(0.0f) == "0.0");
    REQUIRE(recordFloat(0.525f) == "0.525");
    REQUIRE(recordFloat(0.23438352f) == "0.23438352");
    REQUIRE(recordFloat(0.0077191023f) == "0.0077191023");
    REQUIRE(recordFloat(0.9f) == "0.9");
    REQUIRE(recordFloat(1.0f) == "1.0");
    REQUIRE(recordFloat(12.5f) == "12.5");
    REQUIRE(recordFloat(1.0e-4f) == "1.0E-4");
    REQUIRE(recordFloat(2.5e-5f) == "2.5E-5");
    REQUIRE(recordFloat(1.0e7f) == "1.0E7");
    REQUIRE(recordFloat(-0.5f) == "-0.5");
}

TEST_CASE("match key: MusicBrainz id wins, tags ignore case and punctuation", "[aligner][record]") {
    Song tagged = song("a", "Hello", "Adele", 295);
    REQUIRE(matchKey(tagged) == "tag:adele|hello|295");
    REQUIRE(matchKey(song("b", "HELLO!", "  adele ", 295)) == matchKey(tagged));
    REQUIRE(matchKey(song("c", "Tempête", "Slimane", 168)) == "tag:slimane|tempête|168");
    tagged.musicBrainzId = "abc";
    REQUIRE(matchKey(tagged) == "mbid:abc");
    tagged.musicBrainzId = " ";
    REQUIRE(matchKey(tagged) == "tag:adele|hello|295");
    Song bare;
    bare.id = "x";
    REQUIRE(matchKey(bare) == "tag:||0");
}

TEST_CASE("source hash matches the one clients already store", "[aligner][record]") {
    // The live record for this song carries this hash, made from these lyrics.
    const Lyrics lyrics{true, {LyricLine{0, "Instrumental", std::nullopt}}};
    REQUIRE(sourceHash(lyrics) == "a5dfaf92d18a89ea42a34747baa8ba3c377cbb57dfc683f7ec1f4a93fe9824d4");
    // Words don't change it; text, timing and syncing do.
    REQUIRE(sourceHash(Lyrics{true, {LyricLine{0, "Instrumental", std::vector<Word>{{0, 1, "x"}}}}}) ==
            sourceHash(lyrics));
    REQUIRE(sourceHash(Lyrics{false, {LyricLine{std::nullopt, "Instrumental", std::nullopt}}}) != sourceHash(lyrics));
}

TEST_CASE("only scored alignments under an older version are outdated", "[aligner][record]") {
    AlignRecord r{.status = AlignStatus::Ready, .meanScore = 0.6f, .alignVersion = 0};
    REQUIRE(outdated(r, 1));
    REQUIRE_FALSE(outdated(r, 0));
    r.status = AlignStatus::Rejected;
    REQUIRE(outdated(r, 1));
    r.meanScore.reset();
    REQUIRE_FALSE(outdated(r, 1));
    r = AlignRecord{.status = AlignStatus::NoLyrics, .meanScore = 0.1f};
    REQUIRE_FALSE(outdated(r, 1));
}
