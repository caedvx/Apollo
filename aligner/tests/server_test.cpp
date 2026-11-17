// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <set>
#include <stdexcept>

#include <QTcpSocket>

#include "aligner_test_support.hpp"
#include "apollo/aligner/server.hpp"
#include "apollo/services/net/http.hpp"
#include "fake_http_server.hpp"

using namespace apollo;
using namespace apollo::aligner;
using namespace apollo::services;
using namespace apollo::test;
namespace fs = std::filesystem;

namespace {

struct UnusedJob : AlignRunner {
    AlignRecord run(const Song&) override { throw std::logic_error("not started"); }
};

struct NeverBusy : GpuGuard {
    bool othersBusy() override { return false; }
};

/// Accepts bob (any case when `anyCase`) with token "tok".
struct FakeAuth : AuthVerifier {
    bool anyCase = false;
    std::atomic<int> calls = 0;
    bool verify(const std::string& u, const std::string& t, const std::string&) override {
        ++calls;
        const bool bob = anyCase ? (u == "bob" || u == "BOB") : u == "bob";
        return bob && t == "tok";
    }
};

/// The server on a free port over a temp store, with a queue that is never started.
struct Service {
    QTemporaryDir tmp;
    RecordStore store{pathOf(tmp)};
    UnusedJob job;
    NeverBusy gpu;
    WorkQueue queue{job, [] { return std::vector<Song>{}; }, gpu, store};
    FakeAuth auth;
    std::int64_t now = 0;
    AlignerServer server{store, queue,
                         [](const std::string& id) {
                             if (id != "s1" && id != "s2") throw std::runtime_error("no such song");
                             return song(id);
                         },
                         auth, [this] { return now; }};
    std::string base = "http://127.0.0.1:" + std::to_string(server.start("127.0.0.1", 0));
    HttpClient http;

    HttpReply send(const std::string& method, const std::string& path, const Pairs& query = {{"u", "bob"}, {"t", "tok"}, {"s", "salt"}}) {
        HttpRequest request;
        request.method = method;
        request.url = base + path;
        request.query = query;
        return http.send(request);
    }
    HttpReply get(const std::string& path) { return send("GET", path); }
    HttpReply post(const std::string& path) { return send("POST", path); }

    void copyRecord(const std::string& golden, const std::string& songId) {
        fs::copy_file(dataFile(golden), pathOf(tmp) / (songId + ".json"));
    }
};

}  // namespace

TEST_CASE("GET answers are byte-identical to the old service's", "[aligner][server]") {
    Service s;
    const std::pair<const char*, const char*> cases[] = {
        {"ready", "4HSWLCtUvKNH1FZq4n0Ylt"},
        {"rejected", "00xeJ24YAjfLOyLeAbCZXC"},
        {"no-lyrics", "00MK1x9Ecpa5SH7lpMiurn"},
        {"unsupported", "1dVZ2IEyopfBz7qvRJmRCs"},
    };
    for (const auto& [name, id] : cases) {
        INFO(name);
        s.copyRecord(std::string("record-") + name + ".json", id);
        const HttpReply reply = s.get(std::string("/v1/words/") + id);
        REQUIRE(reply.status == 200);
        REQUIRE(reply.header("content-type") == "application/json");
        REQUIRE(reply.body == data(std::string("words-") + name + ".json"));
    }
    const HttpReply unknown = s.get("/v1/words/neverSeen");
    REQUIRE(unknown.status == 200);
    REQUIRE(unknown.body == data("words-unknown.json"));
}

TEST_CASE("missing or wrong credentials are 401 with an empty body", "[aligner][server]") {
    Service s;
    for (const Pairs& query : {Pairs{}, Pairs{{"u", "bob"}, {"t", "bad"}, {"s", "salt"}},
                               Pairs{{"u", "bob"}, {"t", "tok"}}, Pairs{{"u", " "}, {"t", "tok"}, {"s", "x"}}}) {
        const HttpReply words = s.send("GET", "/v1/words/s1", query);
        REQUIRE(words.status == 401);
        REQUIRE(words.body.empty());
        REQUIRE(s.send("POST", "/v1/priority/s1", query).status == 401);
    }
}

TEST_CASE("unknown routes, other methods and HEAD are 404", "[aligner][server]") {
    Service s;
    REQUIRE(s.get("/nope").status == 404);
    REQUIRE(s.get("/v1/words/").status == 404);
    REQUIRE(s.get("/v1/words/s1/").status == 404);
    REQUIRE(s.get("/v1/priority/s1").status == 404);
    REQUIRE(s.post("/v1/words/s1").status == 404);
    REQUIRE(s.send("HEAD", "/v1/words/s1").status == 404);
    REQUIRE(s.get("/nope").body.empty());
}

TEST_CASE("priority: unknown song 404, then one per user every 2 s", "[aligner][server]") {
    Service s;
    REQUIRE(s.post("/v1/priority/zzz").status == 404);
    s.now += 2'000;
    const HttpReply queued = s.post("/v1/priority/s1");
    REQUIRE(queued.status == 202);
    REQUIRE(queued.body.empty());
    REQUIRE(s.post("/v1/priority/s2").status == 429);
    s.now += 2'000;
    REQUIRE(s.post("/v1/priority/s2").status == 202);
}

TEST_CASE("a POST without Content-Length is answered at once", "[aligner][server]") {
    Service s;
    const auto started = std::chrono::steady_clock::now();
    QTcpSocket socket;
    socket.connectToHost("127.0.0.1", static_cast<quint16>(std::stoi(s.base.substr(s.base.rfind(':') + 1))));
    REQUIRE(socket.waitForConnected(2000));
    socket.write("POST /v1/priority/s1?u=bob&t=tok&s=x HTTP/1.1\r\nHost: x\r\n\r\n");
    REQUIRE(socket.waitForReadyRead(2000));
    REQUIRE(socket.readAll().startsWith("HTTP/1.1 202"));
    REQUIRE(std::chrono::steady_clock::now() - started < std::chrono::seconds(2));
    // With a body, the body is read and the connection stays usable for the next request.
    s.now += 2'000;
    HttpRequest withBody;
    withBody.method = "POST";
    withBody.url = s.base + "/v1/priority/s2";
    withBody.query = {{"u", "bob"}, {"t", "tok"}, {"s", "x"}};
    withBody.body = "ignored";
    REQUIRE(s.http.send(withBody).status == 202);
    REQUIRE(s.get("/v1/words/s2").status == 200);
}

TEST_CASE("the priority limit ignores the case of the user name", "[aligner][server]") {
    Service s;
    s.auth.anyCase = true;
    REQUIRE(s.send("POST", "/v1/priority/s1", {{"u", "bob"}, {"t", "tok"}, {"s", "x"}}).status == 202);
    REQUIRE(s.send("POST", "/v1/priority/s2", {{"u", "BOB"}, {"t", "tok"}, {"s", "x"}}).status == 429);
}

TEST_CASE("a prioritised song reports QUEUED; a stored record wins over QUEUED", "[aligner][server]") {
    Service s;
    REQUIRE(s.get("/v1/words/s1").body == R"({"status":"UNKNOWN","record":null})");
    s.post("/v1/priority/s1");
    REQUIRE(s.get("/v1/words/s1").body == R"({"status":"QUEUED","record":null})");
    s.copyRecord("record-rejected.json", "s1");
    REQUIRE(s.get("/v1/words/s1").body.starts_with(R"({"status":"REJECTED","record":{"songId":"00xeJ24YAjfLOyLeAbCZXC")"));
}

TEST_CASE("Navidrome auth pings the server with the caller's credentials", "[aligner][auth]") {
    FakeHttpServer navidrome([](const FakeRequest& request) {
        if (request.path != "/rest/ping") return FakeResponse{.status = 404};
        const bool good = request.param("u") == "Yuru" && request.param("t") == "tok" && request.param("s") == "salt";
        return FakeResponse{.body = std::string(R"({"subsonic-response":{"status":")") + (good ? "ok" : "failed") +
                                    R"(","version":"1.16.1"}})"};
    });
    NavidromeAuth auth(navidrome.url() + "/");
    REQUIRE(auth.verify("Yuru", "tok", "salt"));
    REQUIRE_FALSE(auth.verify("Yuru", "bad", "salt"));
    const FakeRequest first = navidrome.requests().front();
    REQUIRE(first.param("v") == "1.16.1");
    REQUIRE(first.param("c") == "ApolloAligner");
    REQUIRE(first.param("f") == "json");

    navidrome.setHandler([](const FakeRequest&) { return FakeResponse{.status = 500, .body = "down"}; });
    REQUIRE_FALSE(auth.verify("Yuru", "tok", "salt"));
    navidrome.setHandler([](const FakeRequest&) { return FakeResponse{.body = "not json"}; });
    REQUIRE_FALSE(auth.verify("Yuru", "tok", "salt"));
}

TEST_CASE("passing credentials are remembered for ten minutes, failures never", "[aligner][auth]") {
    FakeAuth inner;
    std::int64_t now = 0;
    CachingAuthVerifier cached(inner, [&] { return now; });
    REQUIRE(cached.verify("bob", "tok", "salt"));
    now += 599'000;
    REQUIRE(cached.verify("bob", "tok", "salt"));
    REQUIRE(inner.calls == 1);
    now += 2'000;
    REQUIRE(cached.verify("bob", "tok", "salt"));
    REQUIRE(inner.calls == 2);
    REQUIRE_FALSE(cached.verify("bob", "bad", "salt"));
    REQUIRE_FALSE(cached.verify("bob", "bad", "salt"));
    REQUIRE(inner.calls == 4);
}
