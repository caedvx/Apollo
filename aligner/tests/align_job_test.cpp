// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <functional>

#include "aligner_test_support.hpp"
#include "apollo/aligner/align_job.hpp"

using namespace apollo;
using namespace apollo::aligner;
using namespace apollo::test;
namespace fs = std::filesystem;

namespace {

Song adele() { return song("s1", "Hello", "Adele", 295); }

const Lyrics ENGLISH{true,
                     {LyricLine{1000, "Hello it's me", std::nullopt}, LyricLine{5000, "", std::nullopt},
                      LyricLine{9000, "I was wondering", std::nullopt}}};

const Lyrics HAND_TAGGED{true, {LyricLine{1000, "Hello", std::vector<Word>{{1000, 1500, "Hello"}}}}};

/// Every token gets 100 ms and the same score, as the the old app tests did.
AlignOutput aligned(float score, const Lyrics& source) {
    AlignOutput out;
    out.lyrics.synced = source.synced;
    for (const LyricLine& line : source.lines) {
        std::vector<Word> words;
        std::int64_t at = *line.startMs;
        for (const std::string& token : tokens(line.text)) {
            words.push_back(Word{at, at + 90, token});
            out.scores.push_back(score);
            at += 100;
        }
        out.lyrics.lines.push_back(LyricLine{line.startMs, line.text, std::move(words)});
    }
    return out;
}

struct FakeAligner : Aligner {
    std::function<AlignOutput(const Lyrics&)> answer;
    int calls = 0;
    AlignOutput align(const fs::path&, const Lyrics& lyrics, const std::string& language) override {
        ++calls;
        lastLanguage = language;
        if (!answer) FAIL("the aligner must not run");
        return answer(lyrics);
    }
    std::string lastLanguage;
};

struct Fixture {
    QTemporaryDir tmp;
    RecordStore store;
    std::optional<Lyrics> found;
    FakeAligner aligner;
    fs::path audio;
    std::int64_t now = 42;
    bool advancing = false;
    AlignJob job;

    explicit Fixture(std::optional<Lyrics> lyrics, int alignVersion = CURRENT_ALIGN_VERSION)
        : store(pathOf(tmp) / "records", alignVersion),
          found(std::move(lyrics)),
          audio(pathOf(tmp) / "audio.flac"),
          job(store, [this](const Song&) { return found; },
              [this](const Song&) {
                  services::writeFileAtomically(audio, "fake audio");
                  return audio;
              },
              aligner, Gate{}, [this] { return advancing ? ++now : now; }) {}
};

}  // namespace

TEST_CASE("no lyrics records NO_LYRICS, and a rerun doesn't rewrite it", "[aligner][job]") {
    Fixture f(std::nullopt);
    f.advancing = true;
    const AlignRecord first = f.job.run(adele());
    REQUIRE(first.status == AlignStatus::NoLyrics);
    REQUIRE(first.sourceHash.empty());
    REQUIRE(f.store.get("s1") == first);
    REQUIRE(f.job.run(adele()) == first);
    REQUIRE(f.store.get("s1")->version == first.version);
}

TEST_CASE("hand-authored word tags skip alignment and aren't rewritten", "[aligner][job]") {
    Fixture f(HAND_TAGGED);
    f.advancing = true;
    const AlignRecord first = f.job.run(adele());
    REQUIRE(first.status == AlignStatus::Ready);
    REQUIRE(first.lyrics == HAND_TAGGED);
    REQUIRE_FALSE(first.meanScore);
    REQUIRE(f.job.run(adele()) == first);
    REQUIRE(f.aligner.calls == 0);
}

TEST_CASE("a current record is reused", "[aligner][job]") {
    Fixture f(ENGLISH);
    f.aligner.answer = [](const Lyrics& l) { return aligned(0.9f, l); };
    const AlignRecord first = f.job.run(adele());
    REQUIRE(f.job.run(adele()) == first);
    REQUIRE(f.aligner.calls == 1);
}

TEST_CASE("French is unsupported", "[aligner][job]") {
    Fixture f(Lyrics{false, {LyricLine{std::nullopt, "Je ne regrette rien, élève très été à côté", std::nullopt}}});
    REQUIRE(f.job.run(adele()).status == AlignStatus::UnsupportedLanguage);
    REQUIRE(f.store.get("s1")->status == AlignStatus::UnsupportedLanguage);
}

TEST_CASE("the gate: low scores are rejected, good ones ready", "[aligner][job]") {
    Fixture low(ENGLISH);
    low.aligner.answer = [](const Lyrics& l) { return aligned(0.1f, l); };
    const AlignRecord rejected = low.job.run(adele());
    REQUIRE(rejected.status == AlignStatus::Rejected);
    REQUIRE(rejected.meanScore == 0.1f);
    REQUIRE(rejected.language == "en");
    REQUIRE_FALSE(rejected.lyrics);
    REQUIRE(low.aligner.lastLanguage == "en");

    Fixture good(ENGLISH);
    good.aligner.answer = [](const Lyrics& l) { return aligned(0.8f, l); };
    const AlignRecord ready = good.job.run(adele());
    REQUIRE(ready.status == AlignStatus::Ready);
    REQUIRE(ready.meanScore == 0.8f);
    REQUIRE(ready.version == 42);
    REQUIRE(ready.lyrics->hasWords());
}

TEST_CASE("a high mean with few good words is rejected", "[aligner][job]") {
    const Lyrics five{false, {LyricLine{std::nullopt, "one two three four five", std::nullopt}}};
    Fixture f(five);
    f.aligner.answer = [&](const Lyrics&) { return AlignOutput{five, {1.0f, 0.0f, 0.0f, 0.0f, 0.0f}}; };
    REQUIRE(f.job.run(adele()).status == AlignStatus::Rejected);
}

TEST_CASE("the audio file is deleted after success and after failure", "[aligner][job]") {
    Fixture ok(ENGLISH);
    ok.aligner.answer = [](const Lyrics& l) { return aligned(0.8f, l); };
    ok.job.run(adele());
    REQUIRE_FALSE(fs::exists(ok.audio));

    Fixture failing(ENGLISH);
    failing.aligner.answer = [](const Lyrics&) -> AlignOutput { throw AlignFailed("boom"); };
    REQUIRE_THROWS_AS(failing.job.run(adele()), AlignFailed);
    REQUIRE_FALSE(fs::exists(failing.audio));
    REQUIRE_FALSE(failing.store.get("s1"));
}

TEST_CASE("blank lines survive with an empty word list", "[aligner][job]") {
    Fixture f(ENGLISH);
    f.aligner.answer = [](const Lyrics& l) { return aligned(0.8f, l); };
    const Lyrics out = *f.job.run(adele()).lyrics;
    REQUIRE(out.lines.size() == 3);
    REQUIRE(out.lines[1].text.empty());
    REQUIRE(out.lines[1].words == std::vector<Word>{});
    REQUIRE(f.store.get("s1")->lyrics == out);
}

TEST_CASE("new records carry the current align version; outdated ones are redone", "[aligner][job]") {
    Fixture f(ENGLISH, 3);
    f.aligner.answer = [](const Lyrics& l) { return aligned(0.8f, l); };
    AlignRecord made = f.job.run(adele());
    REQUIRE(made.alignVersion == 3);
    REQUIRE(f.store.get("s1")->alignVersion == 3);

    made.alignVersion = 0;
    f.store.put(made);
    REQUIRE(f.job.run(adele()).alignVersion == 3);
    REQUIRE(f.aligner.calls == 2);
}
