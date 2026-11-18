// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QTemporaryDir>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <unistd.h>
#include <vector>

#include "apollo/artists/artist_aliases_json.hpp"
#include "apollo/services/config/atomic_file.hpp"
#include "apollo/services/config/config_store.hpp"
#include "apollo/services/runtime/app_services.hpp"
#include "fake_http_server.hpp"

using namespace apollo::services;
using namespace apollo::test;
namespace fs = std::filesystem;

namespace {

/// Stands in for secret-tool: one file per keyring user (the last argument), next to the script.
constexpr const char* FAKE_SECRET_TOOL = R"sh(#!/bin/sh
dir=$(dirname "$0")
for last; do :; done
file="$dir/secret-$(printf %s "$last" | tr -c 'A-Za-z0-9' _)"
case "$1" in
  store) cat > "$file" ;;
  lookup) [ -f "$file" ] || exit 1; cat "$file"; echo ;;
  clear) rm -f "$file" ;;
esac
)sh";

const std::string OK = R"({"subsonic-response":{"status":"ok","version":"1.16.1"}})";
const std::string STARRED =
    R"({"subsonic-response":{"status":"ok","version":"1.16.1","starred2":{"song":[)"
    R"({"id":"s1","title":"Loved","musicBrainzId":"rec-1"},{"id":"s2","title":"Untagged"}]}}})";
const std::string ARTISTS =
    R"({"subsonic-response":{"status":"ok","version":"1.16.1","artists":{"index":[{"name":"K","artist":[)"
    R"({"id":"k","name":"Kanye West","albumCount":9},{"id":"y","name":"Ye","albumCount":1}]}]}}})";

/// One server for Navidrome ("/rest/..."), ListenBrainz ("/1/...") and MusicBrainz's artist search, which is always
/// busy; the token "good" is valid.
FakeResponse answer(const FakeRequest& request) {
    if (request.path.ends_with("getStarred2")) return {.body = STARRED};
    if (request.path.ends_with("getArtists")) return {.body = ARTISTS};
    if (request.path == "/ws/2/artist/") return {.status = 503};
    if (request.path == "/1/validate-token") {
        if (request.headers.contains("authorization") && request.headers.at("authorization") == "Token good") {
            return {.body = R"({"valid":true,"user_name":"lb-user"})"};
        }
        return {.body = R"({"valid":false})"};
    }
    if (request.path.starts_with("/1/")) return {.body = R"({"status":"ok"})"};
    return {.body = OK};
}

struct Fixture {
    QTemporaryDir tmp;
    fs::path root{tmp.path().toStdString()};
    DataDirs dirs{root / "config", root / "cache"};
    DataDirs legacy{root / "legacy-config", root / "legacy-cache"};
    FakeHttpServer server{answer};
    std::atomic<int> reservations = 0;

    Fixture() {
        std::ofstream(root / "secret-tool") << FAKE_SECRET_TOOL;
        fs::permissions(root / "secret-tool", fs::perms::owner_all);
    }

    AppOptions options() {
        AppOptions o;
        o.keyring = Keyring((root / "secret-tool").string());
        o.mprisSuffix = "apollotest_settings_" + std::to_string(getpid());
        o.legacy = legacy;
        o.musicBrainzUrl = server.url() + "/ws/2";
        o.listenBrainzUrl = server.url() + "/1";
        o.artistSearchUrl = server.url() + "/ws/2/artist/";
        o.reserveOutput = [this](const Config&) {
            ++reservations;
            return OutputHold{};
        };
        o.extraMpvArgs = {"--ao=null"};
        o.listDevices = [] {
            return std::vector<AlsaDevice>{{"hw:CARD=USB,DEV=0", "USB DAC", 1}, {"hw:CARD=PCH,DEV=0", "Onboard", 0}};
        };
        o.pipewireWarnings = [] { return std::vector<std::string>{"System volume is 80%"}; };
        return o;
    }

    bool hasSecret(const std::string& user) const {
        std::string name = "secret-";
        for (char c : user) name += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
        return fs::exists(root / name);
    }
};

bool waitFor(const std::function<bool()>& done, std::chrono::milliseconds limit = std::chrono::seconds(10)) {
    auto deadline = std::chrono::steady_clock::now() + limit;
    while (!done()) {
        if (std::chrono::steady_clock::now() > deadline) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return true;
}

void logIn(AppServices& app, const std::string& url) {
    bool connected = false;
    auto c = QObject::connect(&app, &AppServices::connected, [&] { connected = true; });
    app.login(url, "tester", "secret");
    REQUIRE(waitFor([&] { return connected; }));
    QObject::disconnect(c);
}

}  // namespace

TEST_CASE("ListenBrainz: a valid token is saved, then Sync all loves the tagged favourites", "[runtime][settings]") {
    Fixture f;
    AppServices app(f.dirs, f.options());
    logIn(app, f.server.url());
    REQUIRE_FALSE(app.brainzState().listenBrainzConnected);

    std::vector<std::string> statuses;
    QObject::connect(&app, &AppServices::brainzChanged, [&] {
        if (app.brainzState().status) statuses.push_back(*app.brainzState().status);
    });

    app.connectListenBrainz("good");
    REQUIRE(waitFor([&] { return app.brainzState().listenBrainzConnected; }));
    CHECK(app.brainzState().status == "Connected to ListenBrainz as lb-user");
    CHECK(f.hasSecret("listenbrainz"));
    REQUIRE(app.session()->brainz);

    app.syncAll();
    CHECK(app.brainzState().busy);
    REQUIRE(waitFor([&] { return !app.brainzState().busy; }));
    CHECK(app.brainzState().status == "Synced 0 album ratings and 1 loved song. 1 had no MusicBrainz ID.");
    CHECK(std::ranges::find(statuses, std::string("Syncing… Loves: 1")) != statuses.end());
    bool loved = false;
    for (const FakeRequest& r : f.server.requests()) {
        if (r.path == "/1/feedback/recording-feedback" && r.body == R"({"recording_mbid":"rec-1","score":1})") loved = true;
    }
    CHECK(loved);

    app.disconnectListenBrainz();
    CHECK_FALSE(app.brainzState().listenBrainzConnected);
    CHECK_FALSE(app.brainzState().status);
    CHECK_FALSE(app.session()->brainz);
    REQUIRE(waitFor([&] { return !f.hasSecret("listenbrainz"); }));
}

TEST_CASE("ListenBrainz: a bad token is refused and nothing is saved", "[runtime][settings]") {
    Fixture f;
    AppServices app(f.dirs, f.options());
    logIn(app, f.server.url());
    app.connectListenBrainz("bad");
    REQUIRE(waitFor([&] { return app.brainzState().status.has_value(); }));
    CHECK(app.brainzState().status == "That ListenBrainz token isn't valid");
    CHECK_FALSE(app.brainzState().listenBrainzConnected);
    CHECK_FALSE(f.hasSecret("listenbrainz"));
}

TEST_CASE("MusicBrainz: connect saves the password and the user, disconnect forgets both", "[runtime][settings]") {
    Fixture f;
    AppServices app(f.dirs, f.options());
    logIn(app, f.server.url());
    int configChanges = 0;
    QObject::connect(&app, &AppServices::configChanged, [&] { ++configChanges; });

    app.connectMusicBrainz("mb-user", "pw");
    REQUIRE(waitFor([&] { return app.brainzState().musicBrainzUser.has_value(); }));
    CHECK(app.brainzState().musicBrainzUser == "mb-user");
    CHECK(app.brainzState().status == "Connected to MusicBrainz as mb-user");
    CHECK(f.hasSecret("musicbrainz:mb-user"));
    CHECK(loadConfig(f.dirs.config).musicBrainzUser == "mb-user");
    CHECK(app.session()->brainz);
    CHECK(configChanges == 1);

    app.setMusicBrainzOn(false);
    CHECK_FALSE(app.brainzState().musicBrainzOn);
    CHECK_FALSE(loadConfig(f.dirs.config).musicBrainzOn);
    CHECK_FALSE(app.session()->brainz);
    app.setMusicBrainzOn(true);

    app.disconnectMusicBrainz();
    CHECK_FALSE(app.brainzState().musicBrainzUser);
    CHECK_FALSE(app.brainzState().status);
    CHECK(loadConfig(f.dirs.config).musicBrainzUser.empty());
    REQUIRE(waitFor([&] { return !f.hasSecret("musicbrainz:mb-user"); }));
}

TEST_CASE("sign out lets the UI go first, ends the session and keeps the saved password", "[runtime][settings]") {
    Fixture f;
    AppServices app(f.dirs, f.options());
    logIn(app, f.server.url());
    bool sessionAliveAtWarning = false;
    bool signedOut = false;
    QObject::connect(&app, &AppServices::aboutToEndSession, [&] { sessionAliveAtWarning = app.session() != nullptr; });
    QObject::connect(&app, &AppServices::signedOut, [&] { signedOut = !app.session(); });
    app.signOut();
    CHECK(sessionAliveAtWarning);
    CHECK(signedOut);
    CHECK(f.hasSecret("tester"));
}

TEST_CASE("an output change restarts the output and re-checks PipeWire", "[runtime][settings]") {
    Fixture f;
    AppServices app(f.dirs, f.options());
    logIn(app, f.server.url());
    int changes = 0;
    QObject::connect(&app, &AppServices::configChanged, [&] { ++changes; });

    app.refreshOutputInfo();
    REQUIRE(waitFor([&] { return app.outputDevices().size() == 2; }));
    CHECK(app.outputWarnings().empty());  // exclusive by default

    // Another interface in exclusive mode: the player reopens the output and takes the new device.
    Config next = app.config();
    next.exclusiveDevice = "hw:CARD=PCH,DEV=0";
    app.setConfig(next);
    CHECK(changes == 1);
    REQUIRE(waitFor([&] { return f.reservations > 0; }));

    bool warned = false;
    QObject::connect(&app, &AppServices::outputInfoChanged, [&] { warned = !app.outputWarnings().empty(); });
    next.outputMode = OutputMode::Shared;
    app.setConfig(next);
    REQUIRE(waitFor([&] { return warned; }));
    CHECK(app.outputWarnings() == std::vector<std::string>{"System volume is 80%"});
    CHECK(loadConfig(f.dirs.config).outputMode == OutputMode::Shared);
}

TEST_CASE("import from the old app reloads the config and reports what it copied", "[runtime][settings]") {
    Fixture f;
    fs::create_directories(f.legacy.config);
    Config legacy;
    legacy.glassStyle = "Liquid";
    legacy.shell = "Islands";
    saveConfig(f.legacy.config, legacy);

    AppServices app(f.dirs, f.options());
    QString summary;
    bool changed = false;
    QObject::connect(&app, &AppServices::imported, [&](const QString& s) { summary = s; });
    QObject::connect(&app, &AppServices::configChanged, [&] { changed = true; });
    app.importFromLegacy();
    REQUIRE(waitFor([&] { return !summary.isEmpty(); }));
    CHECK(summary.startsWith("Imported config.json"));
    CHECK(changed);
    CHECK(app.config().glassStyle == "Liquid");
    CHECK(app.config().shell == "Islands");

    // Not the first launch any more: nothing happens.
    summary.clear();
    app.importOnFirstLaunch();
    bool done = false;
    QObject::connect(&app, &AppServices::loginNeeded, [&] { done = true; });
    app.connectSaved();
    REQUIRE(waitFor([&] { return done; }));
    CHECK(summary.isEmpty());
}

TEST_CASE("on the first launch the import comes before the saved login", "[runtime][settings]") {
    Fixture f;
    fs::create_directories(f.legacy.config);
    Config legacy;
    legacy.serverUrl = f.server.url();
    legacy.user = "legacy-user";
    saveConfig(f.legacy.config, legacy);
    REQUIRE(Keyring((f.root / "secret-tool").string()).set("legacy-user", "pw"));

    AppServices app(f.dirs, f.options());
    bool connected = false;
    QObject::connect(&app, &AppServices::connected, [&] { connected = true; });
    app.importOnFirstLaunch();
    app.connectSaved();
    REQUIRE(waitFor([&] { return connected; }));
    CHECK(app.config().user == "legacy-user");
}

TEST_CASE("an import while signed in reloads what it replaced", "[runtime][settings]") {
    Fixture f;
    AppServices app(f.dirs, f.options());
    logIn(app, f.server.url());
    Session& session = *app.session();
    REQUIRE(session.eq->profiles().empty());
    REQUIRE(session.artists->aliases().members("y") == std::vector<std::string>{"y"});

    // the old app's files: shared output, an EQ profile on by default, taste scores, a cover decision and the
    // MusicBrainz answers that make Ye and Kanye West one artist.
    Config legacy;
    legacy.outputMode = OutputMode::Shared;
    legacy.eqEnabled = true;
    legacy.eqDefaultProfileId = "imported";
    fs::create_directories(f.legacy.config);
    saveConfig(f.legacy.config, legacy);
    auto profile = apollo::EqProfile::parse("Filter 1: ON PK Fc 100 Hz Gain 2 dB Q 1", "From the old app");
    REQUIRE(profile);
    profile->id = "imported";
    EqStore(f.legacy.config / EQ_DIR).save(*profile);
    apollo::TasteSnapshot taste;
    taste.entries["song-1"] = apollo::TasteEntry{.skip = 2, .updatedMs = 1};
    writeFileAtomically(f.legacy.cache / TASTE_FILE, apollo::snapshotToJson(taste));
    writeFileAtomically(f.legacy.cache / COVERS_DIR / "index.json", R"({"cover-1": "native"})");
    writeFileAtomically(f.legacy.cache / ARTISTS_FILE,
                        apollo::artistCacheToJson({{"Kanye West", {{"mb-ye", 100}}}, {"Ye", {{"mb-ye", 100}}}}));

    QString summary;
    QObject::connect(&app, &AppServices::imported, [&](const QString& s) { summary = s; });
    app.importFromLegacy();
    REQUIRE(waitFor([&] { return !summary.isEmpty(); }));
    REQUIRE(app.session() == &session);

    // Shared output: the player reopens it and the PipeWire checks run.
    CHECK(app.config().outputMode == OutputMode::Shared);
    REQUIRE(waitFor([&] { return !app.outputWarnings().empty(); }));
    // EQ: the profile is listed, switched on and applied.
    REQUIRE(session.eq->profiles().size() == 1);
    CHECK(session.eq->enabled());
    REQUIRE(session.eq->active());
    CHECK(session.eq->active()->name == "From the old app");
    // Taste, covers and artists come back from their workers.
    REQUIRE(waitFor([&] { return session.taste->sync().state().entries().contains("song-1"); }));
    REQUIRE(waitFor([&] { return session.art->status("cover-1") == "native"; }));
    REQUIRE(waitFor([&] { return session.artists->aliases().members("y") == std::vector<std::string>{"k", "y"}; }));
}
