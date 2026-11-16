// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QTemporaryDir>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <unistd.h>

#include "apollo/services/config/config_store.hpp"
#include "apollo/services/runtime/app_services.hpp"
#include "fake_http_server.hpp"

using namespace apollo::services;
using namespace apollo::test;
namespace fs = std::filesystem;

namespace {

/// Stands in for secret-tool; keeps one secret in a file next to it.
constexpr const char* FAKE_SECRET_TOOL = R"(#!/bin/sh
dir=$(dirname "$0")
case "$1" in
  store) cat > "$dir/secret" ;;
  lookup) [ -f "$dir/secret" ] || exit 1; cat "$dir/secret"; echo ;;
  clear) rm -f "$dir/secret" ;;
esac
)";

const std::string OK = R"({"subsonic-response":{"status":"ok","version":"1.16.1"}})";
const std::string WRONG_LOGIN =
    R"({"subsonic-response":{"status":"failed","version":"1.16.1","error":{"code":40,"message":"Wrong username or password"}}})";

struct Fixture {
    QTemporaryDir tmp;
    fs::path root{tmp.path().toStdString()};
    DataDirs dirs{root / "config", root / "cache"};

    AppOptions options() {
        fs::path script = root / "secret-tool";
        if (!fs::exists(script)) {
            std::ofstream(script) << FAKE_SECRET_TOOL;
            fs::permissions(script, fs::perms::owner_all);
        }
        return AppOptions{Keyring(script.string()), "apollotest_runtime_" + std::to_string(getpid())};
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

}  // namespace

TEST_CASE("login starts a session and remembers server, user and password", "[runtime]") {
    Fixture f;
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.body = OK}; });
    AppServices app(f.dirs, f.options());
    bool connected = false;
    QObject::connect(&app, &AppServices::connected, [&] { connected = true; });

    app.login(server.url(), "tester", "secret");
    REQUIRE(waitFor([&] { return connected; }));
    REQUIRE(app.session());
    REQUIRE(app.session()->player);
    REQUIRE(app.session()->eq);
    REQUIRE(app.session()->lyrics);
    REQUIRE(loadConfig(f.dirs.config).serverUrl == server.url());
    REQUIRE(loadConfig(f.dirs.config).user == "tester");

    // A second app finds the saved password and connects on its own.
    AppServices again(f.dirs, f.options());
    bool reconnected = false;
    QObject::connect(&again, &AppServices::connected, [&] { reconnected = true; });
    again.connectSaved();
    REQUIRE(waitFor([&] { return reconnected; }));
}

TEST_CASE("a wrong password is reported readably", "[runtime]") {
    Fixture f;
    FakeHttpServer server([](const FakeRequest&) { return FakeResponse{.body = WRONG_LOGIN}; });
    AppServices app(f.dirs, f.options());
    QString message;
    QObject::connect(&app, &AppServices::loginFailed, [&](const QString& m) { message = m; });
    app.login(server.url(), "tester", "nope");
    REQUIRE(waitFor([&] { return !message.isEmpty(); }));
    REQUIRE(message == "Wrong username or password");
    REQUIRE_FALSE(app.session());
}

TEST_CASE("an unreachable server is reported readably", "[runtime]") {
    Fixture f;
    AppServices app(f.dirs, f.options());
    QString message;
    QObject::connect(&app, &AppServices::loginFailed, [&](const QString& m) { message = m; });
    app.login("http://127.0.0.1:1", "tester", "pw");
    REQUIRE(waitFor([&] { return !message.isEmpty(); }));
    REQUIRE(message == "Can't reach Navidrome at http://127.0.0.1:1");
}

TEST_CASE("no saved password asks for a login", "[runtime]") {
    Fixture f;
    AppServices app(f.dirs, f.options());
    bool needed = false;
    QObject::connect(&app, &AppServices::loginNeeded, [&] { needed = true; });
    app.connectSaved();
    REQUIRE(waitFor([&] { return needed; }));
}
