// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QElapsedTimer>

#include <algorithm>

#include "apollo/services/output/alsa_devices.hpp"
#include "apollo/services/output/hw_params.hpp"
#include "apollo/services/output/pipewire_check.hpp"
#include "apollo/services/output/run_command.hpp"

using namespace apollo::services;

namespace {
bool anyContains(const std::vector<std::string>& lines, const std::string& part) {
    return std::ranges::any_of(lines, [&](const std::string& line) { return line.contains(part); });
}
}  // namespace

TEST_CASE("pipewire parses allowed rates", "[output]") {
    std::string out =
        "Found \"settings\" metadata 31\nupdate: id:0 key:'clock.allowed-rates' value:'[ 44100 48000 96000 ]' type:''";
    REQUIRE(pipewire_check::parseAllowedRates(out) == std::vector<int>{44100, 48000, 96000});
    REQUIRE(pipewire_check::parseAllowedRates("nothing here").empty());
}

TEST_CASE("pipewire parses sink volume in any locale", "[output]") {
    REQUIRE(pipewire_check::parseVolume(
                "Volume: front-left: 13108 /  20% / -41,94 dB,   front-right: 13108 /  20% / -41,94 dB") == 20);
    REQUIRE(pipewire_check::parseVolume(
                "Volume: front-left: 65536 / 100% / 0.00 dB,   front-right: 65536 / 100% / 0.00 dB") == 100);
    REQUIRE_FALSE(pipewire_check::parseVolume("garbage"));
}

TEST_CASE("aplay lists devices", "[output]") {
    std::string out =
        "**** List of PLAYBACK Hardware Devices ****\n"
        "card 0: PCH [HDA Intel PCH], device 0: ALC897 Analog [ALC897 Analog]\n"
        "card 2: USB [Scarlett Solo USB], device 0: USB Audio [USB Audio]\n";
    auto devices = alsa_devices::parse(out);
    REQUIRE(devices.size() == 2);
    REQUIRE(devices.back() == AlsaDevice{"hw:CARD=USB,DEV=0", "Scarlett Solo USB", 2});
    REQUIRE(devices.front() == AlsaDevice{"hw:CARD=PCH,DEV=0", "HDA Intel PCH", 0});
}

TEST_CASE("shared mode warns about volume and rates", "[output]") {
    auto w = pipewire_check::warnings(20, {48000});
    REQUIRE(anyContains(w, "volume is 20%"));
    REQUIRE(anyContains(w, "48 kHz"));
    REQUIRE(w.back() ==
            "PipeWire only allows 48 kHz; other rates get resampled. Allow 44.1 kHz, 88.2 kHz, 96 kHz, 176.4 kHz, "
            "192 kHz or use exclusive mode.");
    REQUIRE(pipewire_check::warnings(100, {44100, 48000, 88200, 96000, 176400, 192000}).empty());
    REQUIRE(pipewire_check::warnings(std::nullopt, {}).empty());
}

TEST_CASE("exclusive rate mismatch is an error", "[output]") {
    REQUIRE(exclusiveRateError(352800, 192000, "Scarlett Solo USB") ==
            "Scarlett Solo USB can't play 352.8 kHz natively");
    REQUIRE_FALSE(exclusiveRateError(44100, 44100, "Scarlett Solo USB"));
}

TEST_CASE("hw_params parses running and closed", "[output]") {
    std::string running =
        "access: MMAP_INTERLEAVED\nformat: S32_LE\nsubformat: STD\nchannels: 2\nrate: 44100 (44100/1)\nperiod_size: 512\n";
    REQUIRE(hw_params::parse(running) == DeviceRate{44100, "S32_LE"});
    REQUIRE_FALSE(hw_params::parse("closed\n"));
}

TEST_CASE("sink card from pactl json", "[output]") {
    std::string json =
        R"([{"name":"alsa_output.pci.hdmi","properties":{"alsa.card":"1","alsa.device":"3"}},)"
        R"({"name":"alsa_output.usb-Focusrite","properties":{"alsa.card":"2","alsa.device":"0"}}])";
    REQUIRE(hw_params::sinkCard(json, "alsa_output.usb-Focusrite") == std::pair{2, 0});
    REQUIRE(hw_params::sinkCard(json, "alsa_output.pci.hdmi") == std::pair{1, 3});
    REQUIRE_FALSE(hw_params::sinkCard(json, "missing"));
    REQUIRE_FALSE(hw_params::sinkCard("not json", "missing"));
}

TEST_CASE("run command returns output, fails on non-zero exit and gives up after 5 s", "[output]") {
    REQUIRE(runCommand({"sh", "-c", "echo out; echo err >&2"}) == "out\nerr\n");
    REQUIRE_FALSE(runCommand({"false"}));
    REQUIRE_FALSE(runCommand({"/nonexistent/apollo-command"}));
    REQUIRE_FALSE(runCommand({}));

    QElapsedTimer clock;
    clock.start();
    REQUIRE_FALSE(runCommand({"sleep", "30"}));
    REQUIRE(clock.elapsed() < 7000);
}
