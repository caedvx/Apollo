// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QBuffer>
#include <QTemporaryDir>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/art/hi_res_art.hpp"
#include "apollo/ui/art/server_cover_loader.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

/// Only coverArtUrl matters: "srv/<id>/<size>".
class CoverApi : public SubsonicApi {
public:
    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string&) override { throw ApiError{"unused"}; }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int> size) override {
        return "srv/" + id + "/" + std::to_string(size.value_or(0));
    }
};

std::string png(int side, QColor colour) {
    QImage image(side, side, QImage::Format_RGB32);
    image.fill(colour);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes.toStdString();
}

/// A server answering with a red square of the asked size; counts requests, can be switched off.
struct FakeServer {
    std::atomic<int> requests = 0;
    std::atomic<bool> down = false;
    std::atomic<int> sideOverride = 0;

    ServerCoverLoader::Fetch fetch() {
        return [this](const std::string& url) -> std::optional<std::string> {
            ++requests;
            if (down) return std::nullopt;
            const int side = sideOverride ? sideOverride.load() : std::stoi(url.substr(url.rfind('/') + 1));
            return png(side, Qt::red);
        };
    }
};

/// Records loaded() (QtTest's QSignalSpy isn't linked here).
struct Loaded {
    QStringList covers;
    explicit Loaded(CoverLoader& loader) {
        QObject::connect(&loader, &CoverLoader::loaded, [this](const QString& c) { covers << c; });
    }
};

std::filesystem::path path(const QTemporaryDir& dir) { return dir.path().toStdString(); }

}  // namespace

TEST_CASE("a cover loads once, off the UI thread, then comes from memory", "[cover_loader]") {
    CoverApi api;
    FakeServer server;
    ServerCoverLoader loader(api, nullptr, {}, server.fetch());
    Loaded loaded(loader);

    REQUIRE(loader.get("al-1", 300).isNull());
    REQUIRE(loader.get("al-1", 300).isNull());  // already loading: no second request
    loader.drain();
    REQUIRE(loaded.covers == QStringList{"al-1"});
    REQUIRE(server.requests == 1);

    const QImage image = loader.get("al-1", 300);
    REQUIRE(image.size() == QSize(300, 300));
    REQUIRE(image.pixelColor(10, 10) == QColor(Qt::red));
    // A smaller size is served from the bigger copy.
    REQUIRE(loader.get("al-1", 150).size() == QSize(300, 300));
    REQUIRE(server.requests == 1);
}

TEST_CASE("fetched bytes are kept on disk across loaders", "[cover_loader]") {
    QTemporaryDir dir;
    CoverApi api;
    FakeServer server;
    {
        ServerCoverLoader loader(api, nullptr, path(dir), server.fetch());
        loader.get("al-2", 300);
        loader.drain();
    }
    REQUIRE(std::filesystem::exists(path(dir) / "al-2@300"));

    server.down = true;
    ServerCoverLoader offline(api, nullptr, path(dir), server.fetch());
    offline.get("al-2", 300);
    offline.drain();
    REQUIRE(offline.get("al-2", 300).size() == QSize(300, 300));
    REQUIRE(server.requests == 1);
}

TEST_CASE("unsafe ids never touch the disk", "[cover_loader]") {
    REQUIRE(isSafeCoverName("al-0AgA63VP8wfGCeFvz3UOUk_57174158d092bc53"));
    REQUIRE_FALSE(isSafeCoverName("../etc"));
    REQUIRE_FALSE(isSafeCoverName("a/b"));
    REQUIRE_FALSE(isSafeCoverName(""));

    QTemporaryDir dir;
    CoverApi api;
    FakeServer server;
    ServerCoverLoader loader(api, nullptr, path(dir), server.fetch());
    loader.get("a b", 300);
    loader.drain();
    REQUIRE_FALSE(loader.get("a b", 300).isNull());
    REQUIRE(std::filesystem::is_empty(path(dir)));
}

TEST_CASE("a failed cover is not asked for again straight away", "[cover_loader]") {
    CoverApi api;
    FakeServer server;
    server.down = true;
    ServerCoverLoader loader(api, nullptr, {}, server.fetch());
    Loaded loaded(loader);
    loader.get("al-3", 300);
    loader.drain();
    REQUIRE(loaded.covers.isEmpty());
    REQUIRE(loader.get("al-3", 300).isNull());
    loader.drain();
    REQUIRE(server.requests == 1);
}

TEST_CASE("memory is bounded, least recently used first out", "[cover_loader]") {
    CoverApi api;
    FakeServer server;
    ServerCoverLoader loader(api, nullptr, {}, server.fetch());
    const qsizetype one = QImage(100, 100, QImage::Format_RGB32).sizeInBytes();
    loader.setMemoryLimit(one * 2);
    for (const char* id : {"a", "b"}) {
        loader.get(id, 100);
        loader.drain();
    }
    REQUIRE_FALSE(loader.get("a", 100).isNull());  // touch a: b is now the oldest
    loader.get("c", 100);
    loader.drain();
    REQUIRE(loader.memoryBytes() <= one * 2);
    REQUIRE_FALSE(loader.get("a", 100).isNull());
    REQUIRE_FALSE(loader.get("c", 100).isNull());
    REQUIRE(loader.get("b", 100).isNull());
    loader.drain();
    REQUIRE(server.requests == 4);
}

TEST_CASE("oversized art is scaled down to the asked size", "[cover_loader]") {
    CoverApi api;
    FakeServer server;
    server.sideOverride = 1200;
    ServerCoverLoader loader(api, nullptr, {}, server.fetch());
    loader.get("big", 300);
    loader.drain();
    REQUIRE(loader.get("big", 300).size() == QSize(300, 300));
}

TEST_CASE("large covers prefer HiResArt's file, small ones the server's", "[cover_loader]") {
    QTemporaryDir dir;
    {
        QImage blue(1400, 1400, QImage::Format_RGB32);
        blue.fill(Qt::blue);
        blue.save(dir.filePath("al-4.png"));
        std::ofstream(path(dir) / "index.json") << R"({"al-4": "al-4.png", "al-5": "none:2"})";
    }
    services::HiResArt hiRes([](const std::string&) { return std::string(); }, path(dir));
    CoverApi api;
    FakeServer server;
    ServerCoverLoader loader(api, &hiRes, {}, server.fetch());

    loader.get("al-4", 600);
    loader.get("al-4", 300);
    loader.get("al-5", 600);
    loader.drain();
    const QImage large = loader.get("al-4", 600);
    REQUIRE(large.size() == QSize(600, 600));
    REQUIRE(large.pixelColor(5, 5) == QColor(Qt::blue));
    // al-4 at 300 (under HI_RES_FROM_PX) and al-5 (no better art) came from the server.
    REQUIRE(server.requests == 2);
    REQUIRE(loader.get("al-4", 300).pixelColor(5, 5) == QColor(Qt::red));
    REQUIRE(loader.get("al-5", 600).pixelColor(5, 5) == QColor(Qt::red));
    // An undecided cover is never looked up without its album.
    REQUIRE_FALSE(hiRes.status("al-6").has_value());
    loader.get("al-6", 600);
    loader.drain();
    REQUIRE_FALSE(hiRes.status("al-6").has_value());
}
