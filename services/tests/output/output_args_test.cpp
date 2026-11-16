// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include "apollo/services/output/output_args.hpp"

using namespace apollo::services;

TEST_CASE("output args follow the mode", "[output_args]") {
    Config c;
    c.outputMode = OutputMode::Shared;
    REQUIRE(outputArgs(c) == std::vector<std::string>{"--ao=pipewire"});
    c.outputMode = OutputMode::Exclusive;
    c.exclusiveDevice = "hw:CARD=USB,DEV=0";
    REQUIRE(outputArgs(c) ==
            std::vector<std::string>{"--ao=alsa", "--audio-device=alsa/hw:CARD=USB,DEV=0", "--audio-exclusive=yes"});
}

TEST_CASE("rate error only when rates differ", "[output_args]") {
    REQUIRE(formatKhz(44100) == "44.1 kHz");
    REQUIRE(formatKhz(48000) == "48 kHz");
    REQUIRE(formatKhz(88200) == "88.2 kHz");
    REQUIRE_FALSE(exclusiveRateError(44100, 44100, "DAC"));
    REQUIRE_FALSE(exclusiveRateError(std::nullopt, 44100, "DAC"));
    REQUIRE(exclusiveRateError(44100, 48000, "DAC") == "DAC can't play 44.1 kHz natively");
}
