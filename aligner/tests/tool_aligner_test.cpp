// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <filesystem>

#include "aligner_test_support.hpp"
#include "apollo/aligner/tool_aligner.hpp"

using namespace apollo;
using namespace apollo::aligner;
using namespace apollo::test;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

// The fake "align.py" is a shell script run by /bin/sh in place of tool, with the same arguments.
constexpr const char* ARGS = R"(while [ "$#" -gt 0 ]; do case "$1" in --out) out="$2";; --lyrics) inp="$2";; --lang) lang="$2";; --audio) audio="$2";; esac; shift; done
)";

struct Tool {
    QTemporaryDir tmp;
    fs::path script = pathOf(tmp) / "fake.sh";
    fs::path audio = pathOf(tmp) / "audio.flac";
    explicit Tool(const std::string& body) {
        services::writeFileAtomically(script, std::string(ARGS) + body);
        services::writeFileAtomically(audio, "x");
    }
};

const Lyrics LYRICS{true, {LyricLine{1000, "Hello world", std::nullopt}, LyricLine{4000, "", std::nullopt}}};

}  // namespace

TEST_CASE("the tool's output is parsed into words and scores", "[aligner][tool]") {
    Tool tool(R"(test "$lang" = en || exit 3
test -f "$audio" || exit 5
grep -q '"synced":true' "$inp" || exit 4
grep -q '"startMs":1000,"text":"Hello world"' "$inp" || exit 6
cat > "$out" <<'J'
{"lines":[{"startMs":1000,"text":"Hello world","words":[{"startMs":1000,"endMs":1400,"text":"Hello","score":0.9},{"startMs":1450,"endMs":1900,"text":"world","score":0.5}]},{"startMs":4000,"text":"","words":[]}]}
J
)");
    const AlignOutput out = ToolAligner("/bin/sh", tool.script).align(tool.audio, LYRICS, "en");
    REQUIRE(out.scores == std::vector<float>{0.9f, 0.5f});
    REQUIRE(out.lyrics.synced);
    REQUIRE(out.lyrics.lines.size() == 2);
    REQUIRE(out.lyrics.lines[0].words->at(1) == Word{1450, 1900, "world"});
    REQUIRE(out.lyrics.lines[1].words == std::vector<Word>{});
}

TEST_CASE("unsynced input comes back synced; a line without words gets an empty list", "[aligner][tool]") {
    Tool tool(R"(cat > "$out" <<'J'
{"lines":[{"startMs":2000,"text":"Hello","words":[{"startMs":2000,"endMs":2400,"text":"Hello","score":0.8}]},{"startMs":3000,"text":"x"}]}
J
)");
    const Lyrics plain{false, {LyricLine{std::nullopt, "Hello", std::nullopt}}};
    const AlignOutput out = ToolAligner("/bin/sh", tool.script).align(tool.audio, plain, "en");
    REQUIRE(out.lyrics.synced);
    REQUIRE(out.lyrics.lines[0].startMs == 2000);
    REQUIRE(out.lyrics.lines[1].words == std::vector<Word>{});
}

TEST_CASE("the input file has the old service's shape", "[aligner][tool]") {
    const Lyrics plain{false, {LyricLine{std::nullopt, "a \"b\"", std::nullopt}, LyricLine{5, "c", std::nullopt}}};
    REQUIRE(alignerInput(plain) ==
            R"({"synced":false,"lines":[{"startMs":null,"text":"a \"b\""},{"startMs":5,"text":"c"}]})");
}

TEST_CASE("a failing tool reports its last stderr line", "[aligner][tool]") {
    Tool tool("echo 'Traceback' >&2\necho 'word-align: no GPU' >&2\necho >&2\nexit 1\n");
    REQUIRE_THROWS_WITH(ToolAligner("/bin/sh", tool.script).align(tool.audio, LYRICS, "en"),
                        Catch::Matchers::ContainsSubstring("no GPU"));
    Tool silent("exit 7\n");
    REQUIRE_THROWS_WITH(ToolAligner("/bin/sh", silent.script).align(silent.audio, LYRICS, "en"), "exit 7");
}

TEST_CASE("garbage output and a timeout are AlignFailed", "[aligner][tool]") {
    Tool garbage(R"(echo '{"nope":1}' > "$out")");
    REQUIRE_THROWS_AS(ToolAligner("/bin/sh", garbage.script).align(garbage.audio, LYRICS, "en"), AlignFailed);

    Tool slow("sleep 30\n");
    const auto started = std::chrono::steady_clock::now();
    REQUIRE_THROWS_AS(ToolAligner("/bin/sh", slow.script, 300ms).align(slow.audio, LYRICS, "en"), AlignFailed);
    REQUIRE(std::chrono::steady_clock::now() - started < 5s);
}
