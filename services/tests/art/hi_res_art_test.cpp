// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QTemporaryDir>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <thread>

#include "apollo/services/art/hi_res_art.hpp"
#include "fake_http_server.hpp"

using namespace apollo::services;
using namespace apollo::test;
using namespace std::chrono_literals;

namespace {

std::string jpeg(int px) {
    QImage image(px, px, QImage::Format_RGB32);
    image.fill(Qt::darkBlue);
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "JPG");
    return data.toStdString();
}

std::string fixture(const std::string& path) {
    std::ifstream in(std::string(APOLLO_TEST_DATA_DIR) + "/" + path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
    for (auto pos = s.find(from); pos != std::string::npos; pos = s.find(from, pos + to.size())) s.replace(pos, from.size(), to);
}

bool waitFor(const std::function<bool()>& cond) {
    auto end = std::chrono::steady_clock::now() + 5s;
    while (!cond() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(20ms);
    return cond();
}

HiResArtEndpoints endpoints(const FakeHttpServer& server) {
    return {.itunes = server.url() + "/itunes/search",
            .musicBrainz = server.url() + "/mb/ws/2/release-group/",
            .coverArtArchive = server.url() + "/caa"};
}

const HiResArtTiming fast{.itunesSpacing = 0ms, .mbSpacing = 0ms, .retryDelay = 0ms};

HiResArt::ServerOriginal original(const FakeHttpServer& server) {
    return [url = server.url()](const std::string& id) { return url + "/cover/" + id; };
}

std::filesystem::path path(const QTemporaryDir& dir) { return dir.path().toStdString(); }

}  // namespace

TEST_CASE("low-res original gets iTunes art once", "[hi_res_art]") {
    std::string small = jpeg(600);
    std::string big = jpeg(1500);
    std::string itunes = fixture("itunes/alleyez.json");
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{}; });
    replaceAll(itunes, "https://is1-ssl.mzstatic.com", server.url());
    server.setHandler([&](const FakeRequest& req) {
        if (req.path.starts_with("/cover/")) return FakeResponse{.body = small};
        if (req.path == "/itunes/search") return FakeResponse{.body = itunes};
        return FakeResponse{.body = big};
    });
    QTemporaryDir dir;

    std::optional<std::string> model;
    {
        HiResArt art(original(server), path(dir), endpoints(server), fast);
        REQUIRE_FALSE(art.model("al-2pac", "All Eyez On Me", "2Pac"));
        REQUIRE(waitFor([&] { return art.model("al-2pac", "All Eyez On Me", "2Pac").has_value(); }));
        model = art.model("al-2pac", "All Eyez On Me", "2Pac");
        REQUIRE(model->starts_with("file:"));
        REQUIRE(art.version() == 1);
    }
    QImageReader saved(QString::fromStdString((path(dir) / "al-2pac.jpg").string()));
    REQUIRE(saved.size().width() == 1500);

    auto itunesRequest = server.requests()[1];
    REQUIRE(itunesRequest.param("term") == "2Pac All Eyez On Me");
    REQUIRE(itunesRequest.param("entity") == "album");
    REQUIRE(itunesRequest.param("limit") == "10");

    auto before = server.requests().size();
    HiResArt again(original(server), path(dir), endpoints(server), fast);
    REQUIRE(again.model("al-2pac", "All Eyez On Me", "2Pac") == model);
    std::this_thread::sleep_for(100ms);
    REQUIRE(server.requests().size() == before);  // cached: no network on second run
}

TEST_CASE("high-res original is left alone", "[hi_res_art]") {
    std::string big = jpeg(1200);
    FakeHttpServer server([&](const FakeRequest&) { return FakeResponse{.body = big}; });
    QTemporaryDir dir;
    HiResArt art(original(server), path(dir), endpoints(server), fast);
    art.model("al-big", "Back in Black", "AC/DC");
    REQUIRE(waitFor([&] { return art.status("al-big").has_value(); }));
    REQUIRE(art.status("al-big") == "native");
    auto requests = server.requests();
    REQUIRE(requests.size() == 1);
    REQUIRE(requests[0].path == "/cover/al-big");
}

TEST_CASE("busy catalogue leaves cover undecided", "[hi_res_art]") {
    std::string small = jpeg(600);
    FakeHttpServer server([&](const FakeRequest& req) {
        if (req.path.starts_with("/cover/")) return FakeResponse{.body = small};
        if (req.path == "/itunes/search") return FakeResponse{.body = R"({"results":[]})"};
        return FakeResponse{.status = 503, .body = "busy"};
    });
    QTemporaryDir dir;
    HiResArt art(original(server), path(dir), endpoints(server), fast);
    art.model("al-x", "White Pony", "Deftones");
    auto mbCalls = [&] {
        int n = 0;
        for (const auto& req : server.requests()) n += req.path.starts_with("/mb/") ? 1 : 0;
        return n;
    };
    REQUIRE(waitFor([&] { return mbCalls() == 3; }));
    std::this_thread::sleep_for(200ms);
    REQUIRE_FALSE(art.status("al-x"));
    REQUIRE_FALSE(std::filesystem::exists(path(dir) / "index.json"));
}

TEST_CASE("miss under old matcher is looked up again, and MusicBrainz tries each group", "[hi_res_art]") {
    QTemporaryDir dir;
    std::ofstream(path(dir) / "index.json") << R"({"al-wp":"none"})";
    std::string small = jpeg(600);
    std::string big = jpeg(1200);
    FakeHttpServer server([&](const FakeRequest& req) {
        if (req.path.starts_with("/cover/")) return FakeResponse{.body = small};
        if (req.path == "/itunes/search") return FakeResponse{.body = R"({"results":[]})"};
        if (req.path.starts_with("/mb/")) {
            return FakeResponse{
                .body =
                    R"({"release-groups":[{"id":"noart","title":"White Pony","score":100},{"id":"art","title":"White Pony","score":95}]})"};
        }
        if (req.path.find("/noart/") != std::string::npos) return FakeResponse{.status = 404};
        return FakeResponse{.body = big};
    });
    HiResArt art(original(server), path(dir), endpoints(server), fast);
    REQUIRE_FALSE(art.model("al-wp", "White Pony", "Deftones"));
    REQUIRE(waitFor([&] { return art.status("al-wp") == "al-wp.jpg"; }));

    for (const auto& req : server.requests()) {
        if (!req.path.starts_with("/mb/")) continue;
        REQUIRE(req.param("query") == R"(releasegroup:"White Pony" AND artist:"Deftones")");
        REQUIRE(req.param("fmt") == "json");
        REQUIRE(req.headers.at("user-agent") == "Apollo/1.0 ( https://github.com/caedvx )");
    }
}

TEST_CASE("a found miss is remembered as none:2", "[hi_res_art]") {
    std::string small = jpeg(600);
    FakeHttpServer server([&](const FakeRequest& req) {
        if (req.path.starts_with("/cover/")) return FakeResponse{.body = small};
        if (req.path == "/itunes/search") return FakeResponse{.body = R"({"results":[]})"};
        return FakeResponse{.body = R"({"release-groups":[]})"};
    });
    QTemporaryDir dir;
    HiResArt art(original(server), path(dir), endpoints(server), fast);
    art.model("al-gone", "Nowhere", "Nobody");
    REQUIRE(waitFor([&] { return art.status("al-gone").has_value(); }));
    REQUIRE(art.status("al-gone") == HiResArt::NONE);
    REQUIRE_FALSE(art.model("al-gone", "Nowhere", "Nobody"));
}

TEST_CASE("cover ids that aren't plain file names are never looked up", "[hi_res_art]") {
    QTemporaryDir tmp;
    const auto covers = path(tmp) / "cache" / "covers";
    std::filesystem::create_directories(covers);
    std::ofstream(covers / "index.json") << R"({"al-sneaky":"../../outside.jpg"})";
    std::ofstream(path(tmp) / "outside.jpg") << "x";
    std::string small = jpeg(600);
    FakeHttpServer server([&](const FakeRequest&) { return FakeResponse{.body = small}; });
    HiResArt art(original(server), covers, endpoints(server), fast);
    for (const std::string id : {"../escape", "/etc/passwd", "a/b", "..", "al-..-x", "", "al x"}) {
        REQUIRE_FALSE(art.model(id, "Blue", "Joni Mitchell"));
        REQUIRE_FALSE(art.status(id));
    }
    REQUIRE_FALSE(art.model("al-sneaky", "Blue", "Joni Mitchell"));
    std::this_thread::sleep_for(100ms);
    REQUIRE(server.requests().empty());
}

TEST_CASE("an index replaced on disk is read again: its entries win, ours it lacks stay", "[hi_res_art]") {
    std::string big = jpeg(1200);
    FakeHttpServer server([&](const FakeRequest&) { return FakeResponse{.body = big}; });
    QTemporaryDir dir;
    HiResArt art(original(server), path(dir), endpoints(server), fast);
    art.model("al-ours", "Ours", std::nullopt);
    REQUIRE(waitFor([&] { return art.status("al-ours") == "native"; }));
    std::atomic<int> seen = 0;
    QObject::connect(&art, &HiResArt::versionChanged, &art, [&](int v) { seen = v; }, Qt::DirectConnection);

    std::ofstream(path(dir) / "index.json") << R"({"al-ours": "none:2", "al-theirs": "native"})";
    art.reloadIndex();
    REQUIRE(waitFor([&] { return seen > 0; }));
    CHECK(art.status("al-theirs") == "native");
    CHECK(art.status("al-ours") == "none:2");
    CHECK(seen == art.version());
}
