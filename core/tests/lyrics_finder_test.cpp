// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "apollo/lyrics/lyrics_finder.hpp"
#include "fake_subsonic_api.hpp"

using namespace apollo;
using namespace std::chrono_literals;
using Params = std::vector<std::pair<std::string, std::string>>;

namespace {

std::string readData(const std::string& name) {
    std::ifstream in(std::string(APOLLO_TEST_DATA_DIR) + "/lrclib/" + name);
    REQUIRE(in.is_open());
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

struct Request {
    std::string url;
    Params query;
    Params headers;

    std::string path() const { return url.substr(url.rfind('/') + 1); }
    std::string param(const std::string& name) const {
        for (const auto& [k, v] : query)
            if (k == name) return v;
        return "";
    }
};

class FakeLyricsHttp : public LyricsHttp {
public:
    std::function<std::optional<HttpResponse>(const Request&)> handler;
    std::vector<Request> requests;

    std::optional<HttpResponse> get(const std::string& url, const Params& query, const Params& headers) override {
        requests.push_back({url, query, headers});
        return handler(requests.back());
    }
};

class MemoryStore : public LyricsStore {
public:
    std::map<std::string, Entry> map;

    std::optional<Entry> get(const std::string& songId) override {
        auto it = map.find(songId);
        if (it == map.end()) return std::nullopt;
        return it->second;
    }
    void put(const Song& song, const Entry& entry) override { map[song.id] = entry; }
};

Song videoGames(const std::string& id) {
    Song s;
    s.id = id;
    s.title = "Video Games";
    s.artist = "Lana Del Rey";
    s.album = "Born to Die";
    s.durationSec = 281;
    return s;
}

HttpResponse ok(std::string body) { return {200, std::move(body)}; }
HttpResponse notFoundOnGet() { return {404, R"({"name":"TrackNotFound"})"}; }

struct Rig {
    FakeSubsonicApi api;
    FakeLyricsHttp http;
    MemoryStore store;
    std::vector<std::chrono::milliseconds> slept;

    LyricsFinder make(std::chrono::milliseconds retryDelay = 1500ms) {
        return LyricsFinder(api, http, store, [this](std::chrono::milliseconds d) { slept.push_back(d); }, retryDelay);
    }

    // get -> 404, search -> `results` with `searchStatus`
    void searchOnly(std::string results, int searchStatus = 200) {
        http.handler = [results = std::move(results), searchStatus](const Request& r) -> std::optional<HttpResponse> {
            if (r.path() == "get") return notFoundOnGet();
            return HttpResponse{searchStatus, results};
        };
    }
};

}  // namespace

TEST_CASE("embedded lyrics win without network") {
    Rig rig;
    rig.api.lyrics["s1"] = Lyrics{true, {LyricLine{1000, "from the file", std::nullopt}}};
    rig.http.handler = [](const Request&) { return ok(""); };
    auto got = rig.make().lyrics(videoGames("s1"));
    REQUIRE(got);
    CHECK(got->lines[0].text == "from the file");
    CHECK(rig.http.requests.empty());
}

TEST_CASE("lrclib fallback is cached") {
    Rig rig;
    rig.http.handler = [](const Request& r) {
        CHECK(r.param("artist_name") == "Lana Del Rey");
        CHECK(r.param("duration") == "281");
        return ok(readData("videogames.json"));
    };
    auto first = rig.make().lyrics(videoGames("s2"));
    REQUIRE(first);
    CHECK(first->synced);
    CHECK(first->lines[0].startMs == 19'530);
    rig.make().lyrics(videoGames("s2"));
    CHECK(rig.http.requests.size() == 1);
}

TEST_CASE("request carries the base URL and user agent") {
    Rig rig;
    rig.http.handler = [](const Request&) { return ok(readData("videogames.json")); };
    rig.make().lyrics(videoGames("h1"));
    REQUIRE(rig.http.requests.size() == 1);
    CHECK(rig.http.requests[0].url == "https://lrclib.net/api/get");
    CHECK(rig.http.requests[0].headers == Params{{"User-Agent", "Apollo/1.0 ( https://github.com/caedvx )"}});
    CHECK(rig.http.requests[0].param("album_name") == "Born to Die");
}

TEST_CASE("not found is remembered but overload is retried") {
    Rig rig;
    int status = 503;
    rig.http.handler = [&](const Request&) { return HttpResponse{status, R"({"name":"x"})"}; };
    auto svc = rig.make(0ms);
    CHECK_FALSE(svc.lyrics(videoGames("s3")));
    CHECK_FALSE(svc.lyrics(videoGames("s3")));
    CHECK(rig.http.requests.size() == 12);
    status = 404;
    CHECK_FALSE(svc.lyrics(videoGames("s3")));
    CHECK_FALSE(svc.lyrics(videoGames("s3")));
    CHECK(rig.http.requests.size() == 14);
}

TEST_CASE("unsynced server lyrics are upgraded to synced from lrclib") {
    Rig rig;
    rig.api.lyrics["c1"] = Lyrics{false, {LyricLine{std::nullopt, "[Intro]", std::nullopt}}};
    rig.http.handler = [](const Request&) { return ok(readData("videogames.json")); };
    auto got = rig.make().lyrics(videoGames("c1"));
    REQUIRE(got);
    CHECK(got->synced);
}

TEST_CASE("remastered title is cleaned and search picks matching length") {
    Rig rig;
    rig.http.handler = [](const Request& r) -> std::optional<HttpResponse> {
        if (r.path() == "get") return notFoundOnGet();
        return ok(readData("search_herecomes.json"));
    };
    Song sun;
    sun.id = "hc";
    sun.title = "Here Comes The Sun (Remastered 2009)";
    sun.artist = "The Beatles";
    sun.album = "Abbey Road (Remastered)";
    sun.durationSec = 186;
    auto got = rig.make().lyrics(sun);
    REQUIRE(got);
    CHECK(got->synced);
    bool sawSearch = false;
    for (const auto& r : rig.http.requests) {
        CHECK(r.param("track_name") == "Here Comes The Sun");
        sawSearch = sawSearch || r.path() == "search";
    }
    CHECK(sawSearch);
}

TEST_CASE("busy server is retried") {
    Rig rig;
    int calls = 0;
    rig.http.handler = [&](const Request&) -> std::optional<HttpResponse> {
        if (++calls == 1) return HttpResponse{503, R"({"name":"ServerOverloaded"})"};
        return ok(readData("videogames.json"));
    };
    auto got = rig.make().lyrics(videoGames("b1"));
    REQUIRE(got);
    CHECK(got->synced);
    CHECK(calls == 2);
    CHECK(rig.slept == std::vector<std::chrono::milliseconds>{1500ms});
}

TEST_CASE("retry delay grows with each attempt") {
    Rig rig;
    rig.http.handler = [](const Request&) { return std::optional<HttpResponse>{}; };
    CHECK_FALSE(rig.make().lyrics(videoGames("d1")));
    CHECK(rig.slept == std::vector<std::chrono::milliseconds>{1500ms, 3000ms, 1500ms, 3000ms});
    CHECK(rig.http.requests.size() == 6);
    CHECK(rig.store.map.empty());
}

TEST_CASE("search never takes another song of the same length") {
    Rig rig;
    rig.searchOnly(R"([{"trackName":"Mrs. Robinson","artistName":"Simon & Garfunkel","duration":281,"syncedLyrics":"[00:01.00] wrong song"}])");
    CHECK_FALSE(rig.make().lyrics(videoGames("w1")));
    REQUIRE(rig.store.map.contains("w1"));
    CHECK(std::holds_alternative<LyricsStore::NotFound>(rig.store.map.at("w1")));
}

TEST_CASE("search matches title when length unknown") {
    Rig rig;
    rig.searchOnly(R"([{"trackName":"Other","artistName":"Lana Del Rey","duration":200,"syncedLyrics":"[00:01.00] wrong"},{"trackName":"Video Games","artistName":"Lana Del Rey","duration":200,"syncedLyrics":"[00:02.00] right"}])");
    Song unknownLength = videoGames("u1");
    unknownLength.durationSec.reset();
    auto got = rig.make().lyrics(unknownLength);
    REQUIRE(got);
    CHECK(got->lines[0].text == "right");
}

TEST_CASE("server error on search is not remembered as missing") {
    Rig rig;
    rig.searchOnly("bad gateway", 502);
    CHECK_FALSE(rig.make(0ms).lyrics(videoGames("g1")));
    CHECK_FALSE(rig.store.map.contains("g1"));
}

TEST_CASE("malformed lrclib bodies never throw") {
    Rig rig;
    rig.http.handler = [](const Request&) { return ok("not json {"); };
    CHECK_NOTHROW(rig.make().lyrics(videoGames("m1")));
    CHECK_FALSE(rig.store.map.contains("m1"));
    rig.searchOnly(R"([1, "x", null])");
    CHECK_NOTHROW(rig.make().lyrics(videoGames("m2")));
    rig.searchOnly(R"([{"trackName":5,"duration":"x","syncedLyrics":"null","plainLyrics":"   "}])");
    CHECK_FALSE(rig.make().lyrics(videoGames("m3")));
}

TEST_CASE("plain lyrics are used when no synced ones exist") {
    Rig rig;
    rig.searchOnly(R"([{"trackName":"Video Games","duration":281,"plainLyrics":"one\ntwo"}])");
    auto got = rig.make().lyrics(videoGames("p1"));
    REQUIRE(got);
    CHECK_FALSE(got->synced);
    CHECK(got->lines.size() == 2);
}

TEST_CASE("an api error from the server is treated as no lyrics") {
    Rig rig;
    rig.api.failing = true;
    rig.http.handler = [](const Request&) { return ok(readData("videogames.json")); };
    auto got = rig.make().lyrics(videoGames("e1"));
    REQUIRE(got);
    CHECK(got->synced);
}

TEST_CASE("cached returns only found entries") {
    Rig rig;
    auto svc = rig.make();
    CHECK_FALSE(svc.cached("x"));
    rig.store.map["x"] = LyricsStore::NotFound{};
    CHECK_FALSE(svc.cached("x"));
    rig.store.map["x"] = LyricsStore::Found{Lyrics{false, {}}, true};
    CHECK(svc.cached("x"));
}

TEST_CASE("duo names stay whole") {
    CHECK(LyricsFinder::mainArtist("Simon & Garfunkel") == "Simon & Garfunkel");
    CHECK(LyricsFinder::mainArtist("Kanye West; Lil Wayne") == "Kanye West");
    CHECK(LyricsFinder::mainArtist("The Weeknd featuring Kendrick") == "The Weeknd");
    CHECK(LyricsFinder::mainArtist("Drake ft. Rihanna") == "Drake");
    CHECK(LyricsFinder::mainArtist("A feat. B") == "A");
    CHECK(LyricsFinder::mainArtist(std::nullopt) == "");
}

TEST_CASE("cleanTitle strips editions") {
    CHECK(LyricsFinder::cleanTitle("Here Comes The Sun (Remastered 2009)") == "Here Comes The Sun");
    CHECK(LyricsFinder::cleanTitle("Song [Live]") == "Song");
    CHECK(LyricsFinder::cleanTitle("Song - 2011 Remaster") == "Song");
    CHECK(LyricsFinder::cleanTitle("(Remastered)") == "(Remastered)");
    CHECK(LyricsFinder::cleanTitle("Plain Title") == "Plain Title");
}

TEST_CASE("key keeps non-ascii letters") {
    CHECK(LyricsFinder::key("Beyoncé – Halo!") == "beyoncéhalo");
    CHECK(LyricsFinder::key("Sigur Rós & Jónsi") == "sigurrósandjónsi");
    CHECK(LyricsFinder::key("夜に駆ける") == "夜に駆ける");
}

TEST_CASE("key drops malformed utf-8 without reading past the end") {
    CHECK(LyricsFinder::key("a\xC3") == "a");
    CHECK(LyricsFinder::key("\xFF\xFE" "ab") == "ab");
    CHECK(LyricsFinder::key("x\xE2\x80") == "x");
    CHECK(LyricsFinder::key("") == "");
}

TEST_CASE("key folds Latin Extended-A case") {
    CHECK(LyricsFinder::key("Łódź") == LyricsFinder::key("łódź"));
    CHECK(LyricsFinder::key("łódź") == "łódź");
    CHECK(LyricsFinder::key("Žižek") == "žižek");
    CHECK(LyricsFinder::key("Żywiec") == "żywiec");
    CHECK(LyricsFinder::key("Ÿ") == "ÿ");
}

TEST_CASE("cleanTitle skips the regex for huge titles") {
    const std::string huge(100'000, 'a');
    CHECK(LyricsFinder::cleanTitle(huge) == huge);
}

TEST_CASE("an ApiError from the http layer counts as unreachable") {
    Rig rig;
    rig.http.handler = [](const Request&) -> std::optional<HttpResponse> { throw ApiError{"connection refused"}; };
    CHECK_FALSE(rig.make().lyrics(videoGames("e1")));
    CHECK(rig.http.requests.size() == 6);
    CHECK(rig.slept == std::vector<std::chrono::milliseconds>{1500ms, 3000ms, 1500ms, 3000ms});
    CHECK(rig.store.map.empty());
}
