// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTemporaryDir>

#include <fstream>
#include <functional>
#include <string>

#include "apollo/services/eq/output_watcher.hpp"

using namespace apollo::services;
using namespace std::chrono_literals;

namespace {

void spin(std::chrono::milliseconds ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms.count()) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

bool waitFor(const std::function<bool()>& done, std::chrono::milliseconds ms = 3000ms) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms.count()) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

int lines(const std::string& path) {
    std::ifstream in(path);
    int n = 0;
    for (std::string line; std::getline(in, line);) ++n;
    return n;
}

Config shared() {
    Config c;
    c.outputMode = OutputMode::Shared;
    return c;
}

}  // namespace

TEST_CASE("output watcher recognises sink and server events", "[output_watcher]") {
    REQUIRE(output_watcher::isOutputEvent("Event 'change' on server #10"));
    REQUIRE(output_watcher::isOutputEvent("Event 'new' on sink #61"));
    // A plain substring match, as in the old app, so sink-input events count too.
    REQUIRE(output_watcher::isOutputEvent("Event 'change' on sink-input #120"));
    REQUIRE_FALSE(output_watcher::isOutputEvent("Event 'change' on client #5"));
}

TEST_CASE("output watcher parses get-default-sink output", "[output_watcher]") {
    REQUIRE(output_watcher::parseDefaultSink("alsa_output.usb-Scarlett.analog-stereo\n", true) ==
            "alsa_output.usb-Scarlett.analog-stereo");
    REQUIRE_FALSE(output_watcher::parseDefaultSink("  \n", true));
    REQUIRE_FALSE(output_watcher::parseDefaultSink("sink\n", false));
}

TEST_CASE("output watcher output id per mode", "[output_watcher]") {
    Config c;
    c.exclusiveDevice = "hw:CARD=USB,DEV=0";
    REQUIRE(output_watcher::outputIdFor(c, "ignored") == "alsa:hw:CARD=USB,DEV=0");
    REQUIRE(output_watcher::outputIdFor(shared(), "sink") == "pipewire:sink");
    REQUIRE_FALSE(output_watcher::outputIdFor(shared(), std::nullopt));
}

TEST_CASE("output watcher close stops respawning subscriber", "[output_watcher]") {
    QTemporaryDir tmp;
    std::string starts = tmp.filePath("starts").toStdString();
    OutputWatcher::Options options;
    options.retry = 100ms;
    options.subscribeCommand = {"sh", "-c", "echo x >> \"$0\"", starts};
    OutputWatcher watcher([] { return Config{}; }, options);
    REQUIRE(watcher.outputId() == "alsa:hw:CARD=USB,DEV=0");
    spin(500ms);
    REQUIRE(lines(starts) >= 2);
    watcher.close();
    spin(300ms);
    int after = lines(starts);
    spin(500ms);
    REQUIRE(lines(starts) == after);
}

TEST_CASE("output watcher follows the default sink on events", "[output_watcher]") {
    QTemporaryDir tmp;
    std::string sinkFile = tmp.filePath("sink").toStdString();
    std::ofstream(sinkFile) << "first\n";
    OutputWatcher::Options options;
    options.retry = 100ms;
    options.defaultSinkCommand = {"cat", sinkFile};
    // Emits a sink event, then idles so it isn't restarted in a loop.
    options.subscribeCommand = {"sh", "-c", "sleep 0.3; echo \"Event 'change' on server #1\"; sleep 5"};
    OutputWatcher watcher(shared, options);
    REQUIRE(watcher.outputId() == "pipewire:first");

    std::vector<std::optional<std::string>> seen;
    QObject::connect(&watcher, &OutputWatcher::outputChanged,
                     [&](const std::optional<std::string>& id) { seen.push_back(id); });
    std::ofstream(sinkFile) << "second\n";
    REQUIRE(waitFor([&] { return !seen.empty(); }));
    REQUIRE(seen.back() == "pipewire:second");
    REQUIRE(watcher.outputId() == "pipewire:second");
    watcher.close();
}

TEST_CASE("output watcher without a default sink has no output", "[output_watcher]") {
    OutputWatcher::Options options;
    options.defaultSinkCommand = {"false"};
    options.subscribeCommand = {"/nonexistent/apollo-pactl"};
    OutputWatcher watcher(shared, options);
    REQUIRE_FALSE(watcher.outputId());
}

TEST_CASE("output watcher survives close() from a slot on its own signal", "[output_watcher]") {
    int calls = 0;
    auto config = [&calls] {
        Config c;
        c.exclusiveDevice = "hw:" + std::to_string(calls++);
        return c;
    };
    OutputWatcher::Options options;
    options.retry = 100ms;
    options.subscribeCommand = {"sh", "-c", "echo \"Event 'change' on server #1\""};
    OutputWatcher watcher(config, options);

    int seen = 0;
    QObject::connect(&watcher, &OutputWatcher::outputChanged, [&] {
        ++seen;
        watcher.close();
    });
    REQUIRE(waitFor([&] { return seen > 0; }));
    spin(400ms);
    REQUIRE(seen == 1);
}

TEST_CASE("output id is a registered metatype for queued connections", "[output_watcher]") {
    OutputWatcher::Options options;
    options.defaultSinkCommand = {"false"};
    options.subscribeCommand = {"/nonexistent/apollo-pactl"};
    OutputWatcher watcher([] { return Config{}; }, options);
    REQUIRE(QMetaType::fromType<std::optional<std::string>>().isRegistered());
}
