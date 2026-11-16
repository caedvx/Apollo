// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/eq/eq_lavfi.hpp"

#include <charconv>
#include <cmath>
#include <map>
#include <utility>

#include "apollo/eq/biquad.hpp"

namespace apollo::services::eq_lavfi {

namespace {

constexpr BiquadCoeffs IDENTITY{1.0, 0.0, 0.0, 0.0, 0.0};

bool active(const EqChannel& c) {
    if (c.preampDb != 0.0) return true;
    for (const EqFilter& f : c.filters) {
        if (f.enabled) return true;
    }
    return false;
}

void side(const std::string& name, const EqChannel& c, int sampleRate, bool autoPreamp, std::vector<FilterCommand>& out) {
    double pre = autoPreamp ? biquad::autoPreampDb(c, sampleRate) : c.preampDb;
    out.push_back({"volume@p" + name, "volume", formatDouble(pre) + "dB"});
    for (int i = 0; i < SLOTS; ++i) {
        BiquadCoeffs k = IDENTITY;
        if (i < static_cast<int>(c.filters.size())) {
            k = biquad::coeffs(c.filters[static_cast<std::size_t>(i)], sampleRate).value_or(IDENTITY);
        }
        std::string t = "biquad@" + name + std::to_string(i);
        out.push_back({t, "b0", formatDouble(k.b0)});
        out.push_back({t, "b1", formatDouble(k.b1)});
        out.push_back({t, "b2", formatDouble(k.b2)});
        out.push_back({t, "a1", formatDouble(k.a1)});
        out.push_back({t, "a2", formatDouble(k.a2)});
    }
}

}  // namespace

std::string formatDouble(double value) {
    if (value == 0.0) return std::signbit(value) ? "-0.0" : "0.0";
    char buf[64];
    double magnitude = std::fabs(value);
    // the old app (the old runtime) prints plainly between 1e-3 and 1e7, in E notation outside it, always with a '.'.
    if (magnitude >= 1e-3 && magnitude < 1e7) {
        auto [end, ec] = std::to_chars(buf, buf + sizeof buf, value, std::chars_format::fixed);
        std::string s(buf, end);
        if (s.find('.') == std::string::npos) s += ".0";
        return s;
    }
    auto [end, ec] = std::to_chars(buf, buf + sizeof buf, value, std::chars_format::scientific);
    std::string s(buf, end);  // e.g. "1.5e-05"
    std::size_t e = s.find('e');
    std::string mantissa = s.substr(0, e);
    if (mantissa.find('.') == std::string::npos) mantissa += ".0";
    int exponent = std::stoi(s.substr(e + 1));
    return mantissa + "E" + std::to_string(exponent);
}

bool isActive(const std::optional<EqProfile>& profile) {
    return profile && (active(profile->left) || (profile->right && active(*profile->right)));
}

std::vector<FilterCommand> commands(const EqProfile& profile, int sampleRate, bool autoPreamp) {
    std::vector<FilterCommand> out;
    side("L", profile.left, sampleRate, autoPreamp, out);
    side("R", profile.right.value_or(profile.left), sampleRate, autoPreamp, out);
    return out;
}

std::optional<std::string> build(const std::optional<EqProfile>& profile, int sampleRate, bool autoPreamp) {
    if (!isActive(profile)) return std::nullopt;
    std::map<std::pair<std::string, std::string>, std::string> values;
    for (FilterCommand& c : commands(*profile, sampleRate, autoPreamp)) values[{c.target, c.name}] = std::move(c.value);

    auto chain = [&](const std::string& side) {
        std::string lower = side == "L" ? "l" : "r";
        std::string out = "[" + side + "]volume@p" + side + "=volume=" + values[{"volume@p" + side, "volume"}] +
                          ":precision=double";
        for (int i = 0; i < SLOTS; ++i) {
            std::string t = "biquad@" + side + std::to_string(i);
            out += "," + t + "=b0=" + values[{t, "b0"}] + ":b1=" + values[{t, "b1"}] + ":b2=" + values[{t, "b2"}] +
                   ":a0=1:a1=" + values[{t, "a1"}] + ":a2=" + values[{t, "a2"}] + ":precision=f64";
        }
        return out + "[" + lower + "]";
    };
    return "channelsplit=channel_layout=stereo[L][R];" + chain("L") + ";" + chain("R") +
           ";[l][r]join=inputs=2:channel_layout=stereo";
}

}  // namespace apollo::services::eq_lavfi
