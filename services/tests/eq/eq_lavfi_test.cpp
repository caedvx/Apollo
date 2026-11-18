// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "apollo/eq/biquad.hpp"
#include "apollo/services/eq/eq_lavfi.hpp"

using namespace apollo;
using namespace apollo::services;

namespace {

const EqFilter LEFT{FilterType::Peak, 1000.0, 4.0, 1.0};
const EqFilter RIGHT{FilterType::LowShelf, 100.0, -3.0, 0.7};
const EqProfile PER_EAR{"p", "Per ear", EqChannel{-4.0, {LEFT}}, EqChannel{-2.0, {RIGHT}}};

std::string cmd(const std::vector<FilterCommand>& cmds, const std::string& target, const std::string& name) {
    auto it = std::ranges::find_if(cmds, [&](const FilterCommand& c) { return c.target == target && c.name == name; });
    REQUIRE(it != cmds.end());
    REQUIRE(std::ranges::count_if(cmds, [&](const FilterCommand& c) { return c.target == target && c.name == name; }) == 1);
    return it->value;
}

}  // namespace

TEST_CASE("lavfi per ear applies sides separately", "[eq_lavfi]") {
    auto graph = eq_lavfi::build(PER_EAR, 44100, false);
    REQUIRE(graph);
    REQUIRE(graph->starts_with("channelsplit=channel_layout=stereo[L][R]"));
    REQUIRE(graph->contains("biquad@L31="));
    REQUIRE(graph->contains("biquad@R31="));
    auto cmds = eq_lavfi::commands(PER_EAR, 44100, false);
    auto l = *biquad::coeffs(LEFT, 44100);
    auto r = *biquad::coeffs(RIGHT, 44100);
    REQUIRE(cmd(cmds, "biquad@L0", "b0") == eq_lavfi::formatDouble(l.b0));
    REQUIRE(cmd(cmds, "biquad@R0", "a1") == eq_lavfi::formatDouble(r.a1));
    REQUIRE(cmd(cmds, "biquad@L1", "b0") == "1.0");
    REQUIRE(cmd(cmds, "volume@pL", "volume") == "-4.0dB");
    REQUIRE(cmd(cmds, "volume@pR", "volume") == "-2.0dB");
}

TEST_CASE("shared profile is the same on both ears", "[eq_lavfi]") {
    EqProfile shared = PER_EAR;
    shared.right.reset();
    auto cmds = eq_lavfi::commands(shared, 48000, false);
    REQUIRE(cmd(cmds, "biquad@L0", "b0") == cmd(cmds, "biquad@R0", "b0"));
    REQUIRE(cmd(cmds, "volume@pL", "volume") == cmd(cmds, "volume@pR", "volume"));
}

TEST_CASE("lavfi is null when disabled or empty", "[eq_lavfi]") {
    REQUIRE_FALSE(eq_lavfi::build(std::nullopt, 44100, false));
    EqFilter off = LEFT;
    off.enabled = false;
    EqProfile flat{"f", "Flat", EqChannel{0.0, {off}}, std::nullopt};
    REQUIRE_FALSE(eq_lavfi::build(flat, 44100, false));
}

TEST_CASE("lavfi drops filters above the guard", "[eq_lavfi]") {
    EqProfile high{"h", "High", EqChannel{0.0, {EqFilter{FilterType::Peak, 21000.0, 6.0, 1.0}}}, std::nullopt};
    auto cmds = eq_lavfi::commands(high, 44100, false);
    REQUIRE(cmd(cmds, "biquad@L0", "b0") == "1.0");
    REQUIRE(cmd(cmds, "biquad@L0", "a1") == "0.0");
}

TEST_CASE("auto preamp uses computed headroom", "[eq_lavfi]") {
    EqProfile boost{"b", "Boost", EqChannel{0.0, {EqFilter{FilterType::Peak, 1000.0, 6.0, 1.0}}}, std::nullopt};
    std::string v = cmd(eq_lavfi::commands(boost, 48000, true), "volume@pL", "volume");
    REQUIRE(v.ends_with("dB"));
    double db = std::stod(v.substr(0, v.size() - 2));
    REQUIRE(db >= -6.01);
    REQUIRE(db <= -5.9);
}

TEST_CASE("doubles print plainly or in E notation, always with a '.'", "[eq_lavfi]") {
    REQUIRE(eq_lavfi::formatDouble(1.0) == "1.0");
    REQUIRE(eq_lavfi::formatDouble(-4.0) == "-4.0");
    REQUIRE(eq_lavfi::formatDouble(0.0) == "0.0");
    REQUIRE(eq_lavfi::formatDouble(0.125) == "0.125");
    REQUIRE(eq_lavfi::formatDouble(1.5e-5) == "1.5E-5");
    REQUIRE(eq_lavfi::formatDouble(1e-5) == "1.0E-5");
    REQUIRE(eq_lavfi::formatDouble(12345678.0) == "1.2345678E7");
}
