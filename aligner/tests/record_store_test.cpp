// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <filesystem>

#include "aligner_test_support.hpp"
#include "apollo/aligner/record_json.hpp"
#include "apollo/aligner/record_store.hpp"

using namespace apollo;
using namespace apollo::aligner;
using namespace apollo::test;
namespace fs = std::filesystem;

namespace {

Song adele(const std::string& id) { return song(id, "Hello", "Adele", 295); }

const Lyrics LYRICS{true, {LyricLine{1000, "Hello", std::nullopt}, LyricLine{2000, "it's me", std::nullopt}}};

AlignRecord record(const Song& s) {
    return AlignRecord{.songId = s.id, .matchKey = matchKey(s), .sourceHash = sourceHash(LYRICS),
                       .status = AlignStatus::Ready,
                       .lyrics = Lyrics{true, {LyricLine{1000, "Hello", std::vector<Word>{{1000, 1500, "Hello"}}}}},
                       .language = "en", .meanScore = 0.9f, .version = 1, .alignVersion = CURRENT_ALIGN_VERSION};
}

}  // namespace

TEST_CASE("put then get round-trips; files use the disk format", "[aligner][store]") {
    QTemporaryDir tmp;
    RecordStore store(pathOf(tmp));
    const AlignRecord r = record(adele("a"));
    store.put(r);
    REQUIRE(store.get("a") == r);
    REQUIRE_FALSE(store.get("missing"));
    REQUIRE(services::readTextFile(pathOf(tmp) / "a.json") == recordJson(r, Defaults::Omit));
    // Nothing but the record is left behind.
    REQUIRE(std::distance(fs::directory_iterator(pathOf(tmp)), fs::directory_iterator()) == 1);
}

TEST_CASE("unsafe characters in a song id become '_' in the file name", "[aligner][store]") {
    QTemporaryDir tmp;
    RecordStore store(pathOf(tmp));
    AlignRecord r = record(adele("../x y"));
    store.put(r);
    REQUIRE(fs::exists(pathOf(tmp) / ".._x_y.json"));
    REQUIRE(store.get("../x y") == r);
    store.put(record(adele("é😀!")));
    REQUIRE(fs::exists(pathOf(tmp) / "___.json"));
}

TEST_CASE("re-tagged song matches by key and is re-filed under its new id", "[aligner][store]") {
    QTemporaryDir tmp;
    RecordStore store(pathOf(tmp), CURRENT_ALIGN_VERSION, [] { return std::int64_t{100}; });
    store.put(record(adele("old")));
    const auto hit = store.isCurrent(adele("new"), LYRICS);
    REQUIRE(hit);
    REQUIRE(hit->songId == "new");
    REQUIRE(hit->version == 100);
    REQUIRE(store.get("new")->songId == "new");
    // A fresh store finds it through the index built from the files.
    REQUIRE(RecordStore(pathOf(tmp)).findByKey(matchKey(adele("new")))->songId == "new");
}

TEST_CASE("index keeps the newest record per key", "[aligner][store]") {
    QTemporaryDir tmp;
    {
        RecordStore store(pathOf(tmp));
        AlignRecord older = record(adele("one"));
        AlignRecord newer = record(adele("two"));
        newer.version = 5;
        store.put(newer);
        store.put(older);
    }
    REQUIRE(RecordStore(pathOf(tmp)).findByKey(matchKey(adele("x")))->songId == "two");
}

TEST_CASE("changed lyrics are not current", "[aligner][store]") {
    QTemporaryDir tmp;
    RecordStore store(pathOf(tmp));
    store.put(record(adele("a")));
    REQUIRE_FALSE(store.isCurrent(adele("a"), Lyrics{true, {LyricLine{1000, "Goodbye", std::nullopt}}}));
}

TEST_CASE("an older align version is not current, by id or by key", "[aligner][store]") {
    QTemporaryDir tmp;
    RecordStore store(pathOf(tmp), 1);
    AlignRecord old = record(adele("a"));
    old.alignVersion = 0;
    store.put(old);
    REQUIRE_FALSE(store.isCurrent(adele("a"), LYRICS));
    REQUIRE_FALSE(store.isCurrent(adele("b"), LYRICS));

    AlignRecord rejected = old;
    rejected.status = AlignStatus::Rejected;
    rejected.lyrics.reset();
    store.put(rejected);
    REQUIRE_FALSE(store.isCurrent(adele("a"), LYRICS));

    AlignRecord current = record(adele("a"));
    current.alignVersion = 1;
    store.put(current);
    REQUIRE(store.isCurrent(adele("a"), LYRICS));
}

TEST_CASE("hand-authored words ignore the align version", "[aligner][store]") {
    QTemporaryDir tmp;
    RecordStore store(pathOf(tmp), 1);
    AlignRecord hand = record(adele("a"));
    hand.meanScore.reset();
    hand.language.reset();
    store.put(hand);
    REQUIRE(store.isCurrent(adele("a"), LYRICS));
}

TEST_CASE("unreadable files are skipped", "[aligner][store]") {
    QTemporaryDir tmp;
    services::writeFileAtomically(pathOf(tmp) / "bad.json", "{oops");
    services::writeFileAtomically(pathOf(tmp) / "4HSWLCtUvKNH1FZq4n0Ylt.json", data("record-ready.json"));
    RecordStore store(pathOf(tmp));
    REQUIRE_FALSE(store.get("bad"));
    REQUIRE(store.findByKey("tag:linkinpark|session|144"));
}
