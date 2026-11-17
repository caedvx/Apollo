// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/player/player_controller.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QElapsedTimer>
#include <algorithm>
#include <memory>
#include <set>

#include "player_test_support.hpp"

using namespace apollo;
using namespace apollo::services;
using namespace player_test;

namespace {

struct Hold {
    explicit Hold(std::atomic<int>& held) : held_(held) { ++held_; }
    ~Hold() { --held_; }
    std::atomic<int>& held_;
};

PlayerOptions nullAudio() {
    PlayerOptions o;
    o.extraMpvArgs = {"--ao=null"};
    return o;
}

bool contains(const std::vector<std::string>& v, const std::string& s) { return std::ranges::find(v, s) != v.end(); }

std::vector<std::string> queueIds(const PlayerState& s) {
    std::vector<std::string> ids;
    for (const auto& song : s.queue) ids.push_back(song.id);
    return ids;
}

struct Fixture {
    Api api;
    Config config = [] {
        Config c;
        c.continuousPlay = false;
        return c;
    }();
    RecordingTaste taste;

    // Engines and controllers are made on demand, like the the old app test's lazy properties; members declared later
    // are destroyed first, so controllers go before the engines they use.
    std::vector<std::unique_ptr<MixEngine>> engines;
    std::vector<std::unique_ptr<ContinuousPlay>> continuous;
    std::vector<std::unique_ptr<PlayerController>> controllers;

    std::function<Config()> configGetter() {
        return [this] { return config; };
    }

    PlayerController& make(PlayerOptions options = nullAudio(), bool fixedSettings = false, bool withTaste = false) {
        engines.push_back(withTaste ? std::make_unique<MixEngine>(api, noHooks(), taste) : std::make_unique<MixEngine>(api));
        auto settings = [this, fixedSettings, withTaste] {
            if (fixedSettings) return ContinuousSettings{false, false, 3};
            if (withTaste) return ContinuousSettings{false, false, config.keepPlayed};
            return ContinuousSettings{config.continuousPlay, config.randomFallback, config.keepPlayed};
        };
        continuous.push_back(std::make_unique<ContinuousPlay>(*engines.back(), api, settings));
        controllers.push_back(std::make_unique<PlayerController>(api, *engines.back(), *continuous.back(),
                                                                 configGetter(),
                                                                 withTaste ? static_cast<Taste&>(taste) : noTaste(),
                                                                 std::move(options)));
        return *controllers.back();
    }

    PlayerController& tasteController() { return make(nullAudio(), false, true); }

    void startPicked(PlayerController& c, const std::vector<std::string>& ids) {
        c.playQueue(songs(ids), 0);
        waitFor([&] { return c.state().index == 0 && c.state().playing; });
        taste.picked(ids);
    }
};

}  // namespace

TEST_CASE_METHOD(Fixture, "mpvArgs bit-perfect", "[player]") {
    auto args = make().mpvArgs();
    for (const char* a : {"--volume=100", "--volume-max=100", "--replaygain=no", "--gapless-audio=weak",
                          "--prefetch-playlist=yes", "--idle=yes", "--no-video"}) {
        INFO("missing " << a);
        REQUIRE(contains(args, a));
    }
    REQUIRE(std::ranges::none_of(args, [](const std::string& a) { return a.starts_with("--af"); }));
}

TEST_CASE_METHOD(Fixture, "gapless: no gap between tracks", "[player]") {
    auto& c = make();
    std::vector<int> idleSeen;
    c.onIdleForTest = [&] {
        if (c.state().index >= 0) idleSeen.push_back(c.state().index);
    };
    c.playQueue(songs({"g1", "g2"}), 0);
    waitFor([&] { return c.state().index == 1; });
    REQUIRE(idleSeen.empty());
}

TEST_CASE_METHOD(Fixture, "mixFromCurrent replaces what's coming up", "[player]") {
    std::vector<Song> similar = {song("a")};
    for (int i = 1; i <= 19; ++i) similar.push_back(song("m" + std::to_string(i)));
    similar.push_back(song("m20"));
    api.similar["a"] = similar;
    auto& c = make();
    c.playQueue(songs({"a", "b", "c"}), 0);
    waitFor([&] { return c.state().playing; });
    std::vector<std::string> notices;
    QObject::connect(&c, &PlayerActions::notice, [&](const QString& t) { notices.push_back(t.toStdString()); });
    c.mixFromCurrent();
    waitFor([&] { return c.state().queue.size() == 20; });
    auto ids = queueIds(c.state());
    REQUIRE(ids.front() == "a");
    std::set<std::string> rest(ids.begin() + 1, ids.end());
    REQUIRE(rest.size() == 19);
    for (const auto& id : rest) REQUIRE((id.starts_with("m") && std::stoi(id.substr(1)) >= 1 && std::stoi(id.substr(1)) <= 20));
    REQUIRE(c.state().index == 0);
    REQUIRE(c.mpvPlaylistIdsForTest() == ids);
    waitFor([&] { return !notices.empty(); });
    REQUIRE(notices.back() == "Mix from Title a · 19 songs");
}

TEST_CASE_METHOD(Fixture, "paused stays paused while position updates", "[player]") {
    auto& c = make();
    c.playQueue(songs({"L40"}), 0);
    waitFor([&] { return c.state().playing && c.state().positionMs > 300; });
    c.toggle();
    waitFor([&] { return !c.state().playing; });
    c.seek(2'000);
    delay(600);
    REQUIRE_FALSE(c.state().playing);
}

TEST_CASE_METHOD(Fixture, "mixFrom replaces the queue", "[player]") {
    std::vector<Song> similar;
    for (int i = 1; i <= 29; ++i) similar.push_back(song("x" + std::to_string(i)));
    api.similar["Ls"] = similar;
    auto& c = make();
    c.playQueue(songs({"a", "b"}), 1);
    c.mixFrom("Ls", SeedType::Track, "Seed");
    waitFor([&] { return c.state().queue.size() == 30; });
    auto st = c.state();
    REQUIRE(st.queue.front().id == "Ls");
    REQUIRE(st.index == 0);
    REQUIRE(st.mixSeed == "Seed");
    waitFor([&] { return c.state().playing; });
}

TEST_CASE_METHOD(Fixture, "continuous top-up when two are left", "[player]") {
    config.continuousPlay = true;
    std::vector<Song> similar;
    for (int i = 1; i <= 25; ++i) similar.push_back(song("c" + std::to_string(i)));
    api.similar["t2"] = similar;
    auto& c = make();
    c.playQueue(songs({"t1", "t2", "t3"}), 1);
    waitFor([&] { return c.state().queue.size() >= 28; });
    delay(500);
    REQUIRE(api.similarCalls == 1);
}

TEST_CASE_METHOD(Fixture, "scrobble: now playing, then submission", "[player]") {
    auto& c = make();
    c.playQueue(songs({"p1"}), 0);
    waitFor([&] { return contains(api.scrobbles(), "p1:true"); });
    REQUIRE(api.scrobbles() == std::vector<std::string>{"p1:false", "p1:true"});
}

TEST_CASE_METHOD(Fixture, "live EQ edit needs no restart", "[player]") {
    EqProfile p{"p", "Test", EqChannel{-3.0, {EqFilter{FilterType::Peak, 1000.0, 3.0, 1.0}}}, std::nullopt};
    auto& c = make();
    c.playQueue(songs({"long"}), 0);
    waitFor([&] { return c.state().positionMs > 300; });
    c.setEq(p, false);
    waitFor([&] { return c.state().path && c.state().path->eqOn; });
    const std::string graph = text(c.mpvPropertyForTest("af"));
    INFO(graph);
    REQUIRE(graph.find("biquad@L0") != std::string::npos);
    const auto before = c.state().positionMs;
    EqProfile louder = p;
    louder.left.filters[0].gainDb = 5.0;
    c.setEq(louder, false);
    delay(400);
    REQUIRE(text(c.mpvPropertyForTest("af")) == graph);
    REQUIRE(c.eqCommandsSentForTest >= 1);
    REQUIRE(c.eqCommandsSentForTest <= 10);
    REQUIRE(c.state().positionMs >= before);
    REQUIRE_FALSE(c.state().error);

    c.setEq(std::nullopt, false);
    waitFor([&] { return c.state().path && !c.state().path->eqOn; });
    REQUIRE(text(c.mpvPropertyForTest("af")) == "[]");
}

TEST_CASE_METHOD(Fixture, "exclusive: busy device reports its message", "[player]") {
    config.outputMode = OutputMode::Exclusive;
    auto options = nullAudio();
    options.reserveOutput = [](const Config&) -> OutputHold {
        throw std::runtime_error("Scarlett Solo USB is in use by another app");
    };
    auto& busy = make(options, true);
    busy.playQueue(songs({"b1"}), 0);
    waitFor([&] { return busy.state().error.has_value(); });
    REQUIRE(busy.state().error == "Scarlett Solo USB is in use by another app");
    REQUIRE_FALSE(busy.state().playing);
}

TEST_CASE_METHOD(Fixture, "exclusive: releases the device when the queue ends", "[player]") {
    config.outputMode = OutputMode::Exclusive;
    std::atomic<int> held = 0;
    auto options = nullAudio();
    options.reserveOutput = [&](const Config&) -> OutputHold { return std::make_shared<Hold>(held); };
    auto& c = make(options, true);
    c.playQueue(songs({"r1"}), 0);
    waitFor([&] { return held == 1 && c.state().playing; });
    waitFor([&] { return held == 0; });
}

TEST_CASE_METHOD(Fixture, "mpvArgs ignore user config and scripts", "[player]") {
    auto args = make().mpvArgs();
    REQUIRE(contains(args, "--config=no"));
    REQUIRE(contains(args, "--load-scripts=no"));
    REQUIRE(contains(args, "--gapless-audio=weak"));  // yes resamples mixed-rate queues
}

TEST_CASE_METHOD(Fixture, "mixed-rate queue: output follows each track", "[player]") {
    auto& c = make();
    c.playQueue(songs({"lo", "hi1"}), 0);
    waitFor([&] { return c.state().index == 1; });
    waitFor([&] { return c.state().path && c.state().path->fileRate == 96000; });
    waitFor([&] { return text(c.mpvPropertyForTest("audio-out-params")).find("96000") != std::string::npos; });
}

TEST_CASE_METHOD(Fixture, "purge keeps the current song and scrobbles only real starts", "[player]") {
    config.continuousPlay = true;
    config.keepPlayed = 3;
    std::vector<std::string> ids;
    for (int i = 0; i <= 11; ++i) ids.push_back("L" + std::to_string(i));
    std::vector<Song> similar;
    for (int i = 1; i <= 25; ++i) similar.push_back(song("c" + std::to_string(i)));
    api.similar["L10"] = similar;
    auto& c = make();
    c.playQueue(songs(ids), 10);
    waitFor([&] { return c.state().queue.size() == 5 + 25; });
    delay(300);
    auto st = c.state();
    REQUIRE(st.current()->id == "L10");
    REQUIRE(st.index == 3);
    std::vector<std::string> nowPlaying;
    for (const auto& s : api.scrobbles())
        if (s.ends_with(":false")) nowPlaying.push_back(s);
    REQUIRE(nowPlaying == std::vector<std::string>{"L10:false"});
}

TEST_CASE_METHOD(Fixture, "restartOutput: later tracks start at zero", "[player]") {
    auto& c = make();
    c.playQueue(songs({"L20", "s21"}), 0);
    waitFor([&] { return c.state().positionMs > 1'500; });
    c.restartOutput();
    waitFor([&] { return c.state().index == 1; }, 15'000);
    delay(200);
    INFO("second track started at " << c.state().positionMs);
    REQUIRE(c.state().positionMs < 1'500);
}

TEST_CASE_METHOD(Fixture, "device open failure is shown and stops", "[player]") {
    PlayerOptions options;
    // A card name that cannot exist, so no real device is touched.
    options.extraMpvArgs = {"--ao=alsa", "--audio-device=alsa/hw:CARD=NoSuchCard,DEV=0"};
    auto& c = make(options);
    c.playQueue(songs({"f1", "f2", "f3"}), 0);
    waitFor([&] { return c.state().error.has_value(); });
    REQUIRE_FALSE(c.state().playing);
    delay(500);
    REQUIRE(api.scrobbles().size() <= 1);
}

TEST_CASE_METHOD(Fixture, "EQ before playback does not take the device", "[player]") {
    config.outputMode = OutputMode::Exclusive;
    std::atomic<int> held = 0;
    auto options = nullAudio();
    options.reserveOutput = [&](const Config&) -> OutputHold { return std::make_shared<Hold>(held); };
    auto& c = make(options);
    c.setEq(EqProfile::parse("Filter 1: ON PK Fc 1000 Hz Gain 2 dB Q 1", "x"), true);
    delay(800);
    REQUIRE(held == 0);
    REQUIRE_FALSE(c.mpvAliveForTest());
}

TEST_CASE_METHOD(Fixture, "track mix does not race Continuous Play", "[player]") {
    config.continuousPlay = true;
    api.similarDelayMs = 400;
    std::vector<Song> similar;
    for (int i = 1; i <= 29; ++i) similar.push_back(song("x" + std::to_string(i)));
    api.similar["seed"] = similar;
    std::vector<Song> similar2;
    for (int i = 1; i <= 25; ++i) similar2.push_back(song("x" + std::to_string(i)));
    api.similar2["ar1"] = similar2;
    auto& c = make();
    c.mixFrom("seed", SeedType::Track, "Seed");
    waitFor([&] { return c.state().queue.size() >= 30; });
    delay(800);
    auto ids = queueIds(c.state());
    std::set<std::string> unique(ids.begin(), ids.end());
    REQUIRE(unique.size() == ids.size());
    REQUIRE(ids.size() == 30);
}

TEST_CASE_METHOD(Fixture, "empty artist mix says so", "[player]") {
    auto& c = make();
    c.mixFrom("nobody", SeedType::Artist, "Nobody");
    waitFor([&] { return c.state().error.has_value(); });
    REQUIRE(c.state().error == "No similar songs found for Nobody");
}

TEST_CASE_METHOD(Fixture, "shared badge uses the real device rate", "[player]") {
    auto options = nullAudio();
    options.deviceRateProbe = [] { return std::optional<DeviceRate>(DeviceRate{48000, "S32_LE"}); };
    auto& c = make(options);
    c.playQueue(songs({"L30"}), 0);
    waitFor([&] { return c.state().path && c.state().path->deviceRate == 48000; });
    REQUIRE(c.state().path->fileRate == 44100);
}

TEST_CASE_METHOD(Fixture, "setVolume applies to mpv and persists", "[player]") {
    int saved = -1;
    config.volume = 80;
    auto options = nullAudio();
    options.saveVolume = [&](int v) { saved = v; };
    auto& c = make(options, true);
    REQUIRE(contains(c.mpvArgs(), "--volume=80"));
    c.playQueue(songs({"v1"}), 0);
    waitFor([&] { return c.state().playing; });
    c.setVolume(62);
    waitFor([&] { return text(c.mpvPropertyForTest("volume")).starts_with("62"); });
    REQUIRE(c.state().volume == 62);
    REQUIRE(saved == 62);
}

TEST_CASE_METHOD(Fixture, "next early on a picked song is a skip", "[player][taste]") {
    auto& c = tasteController();
    startPicked(c, {"k1", "k2"});
    c.next();
    waitFor([&] { return c.state().index == 1; });
    REQUIRE(taste.events() == std::vector<std::string>{"skip:k1"});
}

TEST_CASE_METHOD(Fixture, "next early on a hand-queued song is not a skip", "[player][taste]") {
    auto& c = tasteController();
    c.playQueue(songs({"h1", "h2"}), 0);
    waitFor([&] { return c.state().index == 0 && c.state().playing; });
    c.next();
    waitFor([&] { return c.state().index == 1; });
    REQUIRE(taste.events().empty());
}

TEST_CASE_METHOD(Fixture, "replacing the queue is not a skip", "[player][taste]") {
    auto& c = tasteController();
    startPicked(c, {"r1", "r2"});
    c.playQueue(songs({"x1"}), 0);
    waitFor([&] {
        const PlayerState s = c.state();
        return s.current() && s.current()->id == "x1";
    });
    for (const auto& e : taste.events()) REQUIRE_FALSE(e.starts_with("skip"));
}

TEST_CASE_METHOD(Fixture, "natural end is a full play", "[player][taste]") {
    auto& c = tasteController();
    startPicked(c, {"n1", "n2"});
    waitFor([&] { return c.state().index == 1; });
    REQUIRE(taste.events() == std::vector<std::string>{"play:n1"});
}

TEST_CASE_METHOD(Fixture, "jumping to another song is a skip", "[player][taste]") {
    auto& c = tasteController();
    startPicked(c, {"j1", "j2", "j3"});
    c.jumpTo(2);
    waitFor([&] { return c.state().index == 2; });
    REQUIRE(taste.events() == std::vector<std::string>{"skip:j1"});
}

TEST_CASE_METHOD(Fixture, "destroying mid-mix does not hang", "[player][shutdown]") {
    api.similarDelayMs = 30'000;
    auto& c = make();
    c.mixFrom("slow", SeedType::Artist, "Slow");
    waitFor([&] { return api.similarCalls > 0; });
    QElapsedTimer timer;
    timer.start();
    controllers.clear();
    REQUIRE(timer.elapsed() < 2'000);
}

TEST_CASE_METHOD(Fixture, "destroying mid-top-up does not hang", "[player][shutdown]") {
    config.continuousPlay = true;
    api.similarDelayMs = 30'000;
    auto& c = make();
    c.playQueue(songs({"u1"}), 0);
    waitFor([&] { return api.similarCalls > 0; });
    QElapsedTimer timer;
    timer.start();
    controllers.clear();
    REQUIRE(timer.elapsed() < 2'000);
}

TEST_CASE_METHOD(Fixture, "destroying while a top-up waits for the UI thread does not hang", "[player][shutdown]") {
    config.continuousPlay = true;
    auto& c = make();
    c.playQueue(songs({"w1"}), 0);
    // Once the track has started, the top-up is posted; without the event loop its first queue read waits.
    waitFor([&] {
        const PlayerState s = c.state();
        return s.current() != nullptr && s.playing;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    QElapsedTimer timer;
    timer.start();
    controllers.clear();
    REQUIRE(timer.elapsed() < 2'000);
}

TEST_CASE_METHOD(Fixture, "a song that fails to load keeps queue and mpv in step", "[player]") {
    auto& c = make();
    c.playQueue(songs({"q1", "bad1", "q3"}), 0);
    waitFor([&] { return c.state().error.has_value(); });
    REQUIRE(queueIds(c.state()) == std::vector<std::string>{"q1"});
    REQUIRE(c.mpvPlaylistIdsForTest() == std::vector<std::string>{"q1"});

    c.playQueue(songs({"L60"}), 0);
    waitFor([&] { return c.state().playing; });
    c.enqueue(songs({"q2", "bad2", "q4"}));
    waitFor([&] { return c.state().error.has_value(); });
    REQUIRE(queueIds(c.state()) == std::vector<std::string>{"L60", "q2"});
    REQUIRE(c.mpvPlaylistIdsForTest() == std::vector<std::string>{"L60", "q2"});
}

TEST_CASE_METHOD(Fixture, "a mix that throws still ends", "[player]") {
    auto& c = make();
    std::vector<std::string> notices;
    QObject::connect(&c, &PlayerActions::notice, [&](const QString& t) { notices.push_back(t.toStdString()); });
    // The seed itself loads, then the similar-songs call throws something that is not an ApiError.
    c.mixFrom("boom", SeedType::Track, "Boom");
    waitFor([&] { return !notices.empty(); });
    REQUIRE(notices.back() == "Mix from Boom");
}

TEST_CASE_METHOD(Fixture, "a failed file does not swallow the next user action", "[player]") {
    auto& c = make();
    c.playQueue(songs({"Xgone", "L61"}), 0);
    waitFor([&] { return c.state().error.has_value(); });
    REQUIRE(c.state().error->starts_with("Playback failed: "));
    c.jumpTo(1);
    waitFor([&] { return c.state().index == 1 && c.state().playing && c.state().positionMs > 0; });
    REQUIRE(c.mpvPlaylistIdsForTest() == std::vector<std::string>{"Xgone", "L61"});
}

TEST_CASE_METHOD(Fixture, "a new queue starts clean of the old song", "[player]") {
    auto& c = make();
    c.playQueue(songs({"L62"}), 0);
    waitFor([&] { return c.state().positionMs > 2'000 && c.state().durationMs > 0; });
    std::vector<PlayerState> seen;
    QObject::connect(&c, &PlayerActions::stateChanged, [&] {
        if (!c.state().queue.empty() && c.state().queue.front().id == "L63") seen.push_back(c.state());
    });
    c.playQueue(songs({"L63"}), 0);
    waitFor([&] { return !seen.empty(); });
    delay(300);
    REQUIRE(seen.front().durationMs == 0);
    for (const auto& s : seen) REQUIRE(s.positionMs < 1'500);
}

TEST_CASE_METHOD(Fixture, "destroying while the device probe waits does not hang", "[player][shutdown]") {
    std::atomic<int> probes = 0;
    auto options = nullAudio();
    options.deviceRateProbe = [&] {
        ++probes;
        return std::optional<DeviceRate>(DeviceRate{48000, "S32_LE"});
    };
    auto& c = make(options);
    c.playQueue(songs({"L64"}), 0);
    waitFor([&] { return c.state().playing; });
    QElapsedTimer timer;
    timer.start();
    controllers.clear();
    REQUIRE(timer.elapsed() < PlayerController::PROBE_DELAY_MS);
    REQUIRE(probes == 0);
}
