// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <functional>
#include <thread>

#include "apollo/services/taste/file_taste_cache.hpp"
#include "apollo/services/taste/taste_service.hpp"
#include "fake_subsonic_api.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

Song song(const std::string& id) {
    Song s;
    s.id = id;
    s.artistId = "artist-" + id;
    return s;
}

bool eventually(const std::function<bool()>& condition) {
    const auto until = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < until) {
        if (condition()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return condition();
}

bool created(FakeSubsonicApi& api) {
    const auto calls = api.calls();
    return std::ranges::find(calls, "createPlaylist:Auto DJ: buried") != calls.end();
}

fs::path tasteFile(const QTemporaryDir& tmp) { return fs::path(tmp.path().toStdString()) / "taste.json"; }

}  // namespace

TEST_CASE("flushes periodically after a record", "[taste_service]") {
    QTemporaryDir tmp;
    FakeSubsonicApi api;
    TasteService service(api, tasteFile(tmp), 50ms);
    service.taste().skipped(song("s1"));
    REQUIRE(eventually([&] { return created(api); }));
    const auto playlists = api.playlists();
    REQUIRE(playlists.at("pl0").playlist.comment);
    REQUIRE(playlists.at("pl0").playlist.comment->find("s1") != std::string::npos);
}

TEST_CASE("flush is free when nothing changed", "[taste_service]") {
    QTemporaryDir tmp;
    FakeSubsonicApi api;
    {
        TasteService service(api, tasteFile(tmp), 20ms);
        std::this_thread::sleep_for(150ms);
    }
    REQUIRE(api.calls().empty());
}

TEST_CASE("destroying drains queued records, then flushes once", "[taste_service]") {
    QTemporaryDir tmp;
    FakeSubsonicApi api;
    const auto start = std::chrono::steady_clock::now();
    {
        TasteService service(api, tasteFile(tmp), 1h);
        service.taste().playedThrough(song("s1"));
        service.taste().skipped(song("s2"));
    }
    REQUIRE(std::chrono::steady_clock::now() - start < 2s);
    REQUIRE(created(api));
    const auto saved = FileTasteCache(tasteFile(tmp)).load();
    REQUIRE(saved);
    REQUIRE(saved->entries.contains("s1"));
    REQUIRE(saved->entries.contains("s2"));
}

TEST_CASE("starts from the cache file and pushes it", "[taste_service]") {
    QTemporaryDir tmp;
    TasteSnapshot snapshot;
    snapshot.entries["s7"] = TasteEntry{.skip = 0, .play = 0, .updatedMs = currentTimeMs(), .artistId = {}, .banned = true};
    FileTasteCache(tasteFile(tmp)).save(snapshot);

    FakeSubsonicApi api;
    TasteService service(api, tasteFile(tmp), 1h);
    REQUIRE(eventually([&] { return created(api); }));
    REQUIRE(eventually([&] {
        const auto playlists = api.playlists();
        const auto& songs = playlists.at("pl0").songs;
        return songs.size() == 1 && songs[0].id == "s7";
    }));
}

TEST_CASE("an offline server keeps the record in the cache file", "[taste_service]") {
    QTemporaryDir tmp;
    FakeSubsonicApi api;
    api.setFailing(true);
    {
        TasteService service(api, tasteFile(tmp), 20ms);
        service.taste().skipped(song("s1"));
        std::this_thread::sleep_for(100ms);
    }
    const auto saved = FileTasteCache(tasteFile(tmp)).load();
    REQUIRE(saved);
    REQUIRE(saved->entries.contains("s1"));
}

TEST_CASE("replace takes new scores in place of the old and pushes them", "[taste_service]") {
    QTemporaryDir tmp;
    FakeSubsonicApi api;
    TasteService service(api, tasteFile(tmp), 20ms);
    service.taste().skipped(song("s1"));
    TasteSnapshot imported;
    imported.entries["s9"] = TasteEntry{.skip = 0, .play = 0, .updatedMs = currentTimeMs(), .artistId = {}, .banned = true};
    service.replace(imported);
    REQUIRE(eventually([&] {
        const auto saved = FileTasteCache(tasteFile(tmp)).load();
        return saved && saved->entries.contains("s9") && !saved->entries.contains("s1");
    }));
    REQUIRE(eventually([&] {
        const auto playlists = api.playlists();
        return playlists.contains("pl0") && playlists.at("pl0").songs.size() == 1 && playlists.at("pl0").songs[0].id == "s9";
    }));
}
