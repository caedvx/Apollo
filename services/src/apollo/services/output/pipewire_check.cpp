// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/output/pipewire_check.hpp"

#include <algorithm>
#include <charconv>
#include <regex>

#include "apollo/services/output/output_args.hpp"
#include "apollo/services/output/run_command.hpp"

namespace apollo::services::pipewire_check {

namespace {
std::optional<int> toInt(const std::string& s) {
    int value = 0;
    auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc{} || end != s.data() + s.size()) return std::nullopt;
    return value;
}

std::string joinKhz(const std::vector<int>& rates) {
    std::string out;
    for (int rate : rates) {
        if (!out.empty()) out += ", ";
        out += formatKhz(rate);
    }
    return out;
}
}  // namespace

std::vector<int> parseAllowedRates(std::string_view out) {
    static const std::regex rates_re(R"(clock\.allowed-rates' value:'\[([^\]]*)\])");
    static const std::regex separator_re(R"([\s,]+)");
    std::string text(out);
    std::smatch m;
    if (!std::regex_search(text, m, rates_re)) return {};
    std::string inner = m.str(1);
    std::vector<int> rates;
    for (std::sregex_token_iterator it(inner.begin(), inner.end(), separator_re, -1), end; it != end; ++it) {
        if (auto rate = toInt(it->str())) rates.push_back(*rate);
    }
    return rates;
}

std::optional<int> parseVolume(std::string_view out) {
    static const std::regex volume_re(R"((\d+)%)");
    std::string text(out);
    std::optional<int> lowest;
    for (std::sregex_iterator it(text.begin(), text.end(), volume_re), end; it != end; ++it) {
        auto value = toInt(it->str(1));
        if (value && (!lowest || *value < *lowest)) lowest = value;
    }
    return lowest;
}

std::vector<int> allowedRates() {
    return parseAllowedRates(runCommand({"pw-metadata", "-n", "settings", "0", "clock.allowed-rates"}).value_or(""));
}

std::optional<int> sinkVolumePercent() {
    auto out = runCommand({"pactl", "get-sink-volume", "@DEFAULT_SINK@"});
    if (!out) return std::nullopt;
    return parseVolume(*out);
}

std::vector<std::string> warnings(std::optional<int> volume, const std::vector<int>& allowedRates) {
    std::vector<std::string> result;
    if (volume && *volume < 100) {
        result.push_back("System output volume is " + std::to_string(*volume) +
                         "%, so PipeWire scales the signal. Set it to 100% and use the interface's knob for "
                         "bit-perfect playback.");
    }
    std::vector<int> missing;
    for (int rate : BIT_PERFECT_RATES) {
        if (!std::ranges::contains(allowedRates, rate)) missing.push_back(rate);
    }
    if (!allowedRates.empty() && !missing.empty()) {
        result.push_back("PipeWire only allows " + joinKhz(allowedRates) + "; other rates get resampled. Allow " +
                         joinKhz(missing) + " or use exclusive mode.");
    }
    return result;
}

std::vector<std::string> current() { return warnings(sinkVolumePercent(), allowedRates()); }

}  // namespace apollo::services::pipewire_check
