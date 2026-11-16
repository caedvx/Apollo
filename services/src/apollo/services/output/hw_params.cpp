// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/output/hw_params.hpp"

#include <charconv>
#include <fstream>
#include <regex>
#include <sstream>

#include <nlohmann/json.hpp>

#include "apollo/services/output/alsa_devices.hpp"
#include "apollo/services/output/run_command.hpp"

namespace apollo::services::hw_params {

namespace {
std::optional<int> toInt(const std::string& s) {
    int value = 0;
    auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc{} || end != s.data() + s.size()) return std::nullopt;
    return value;
}

/// First capture of `re` on any line, like a the old app MULTILINE `^...` find.
std::optional<std::string> findOnLine(std::string_view text, const std::regex& re) {
    std::istringstream in{std::string(text)};
    std::string line;
    while (std::getline(in, line)) {
        std::smatch m;
        if (std::regex_search(line, m, re)) return m.str(1);
    }
    return std::nullopt;
}

/// pactl writes numbers as strings ("alsa.card": "2"); a plain number is accepted too.
std::optional<int> intProperty(const nlohmann::json& props, const char* key) {
    if (!props.is_object() || !props.contains(key)) return std::nullopt;
    const auto& value = props[key];
    if (value.is_string()) return toInt(value.get<std::string>());
    if (value.is_number_integer()) return value.get<int>();
    return std::nullopt;
}

std::string trim(const std::string& s) {
    const auto* space = " \t\r\n\f\v";
    auto first = s.find_first_not_of(space);
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(space) - first + 1);
}
}  // namespace

std::optional<DeviceRate> parse(std::string_view text) {
    static const std::regex rate_re(R"(^rate:\s*(\d+))");
    static const std::regex format_re(R"(^format:\s*(\S+))");
    auto rateText = findOnLine(text, rate_re);
    if (!rateText) return std::nullopt;
    auto rate = toInt(*rateText);
    if (!rate) return std::nullopt;
    return DeviceRate{rate, findOnLine(text, format_re)};
}

std::optional<DeviceRate> read(int card, int device) {
    std::ifstream file("/proc/asound/card" + std::to_string(card) + "/pcm" + std::to_string(device) + "p/sub0/hw_params");
    if (!file) return std::nullopt;
    std::ostringstream text;
    text << file.rdbuf();
    return parse(text.str());
}

std::optional<std::pair<int, int>> sinkCard(std::string_view pactlJson, const std::string& sink) {
    auto sinks = nlohmann::json::parse(pactlJson, nullptr, false);
    if (!sinks.is_array()) return std::nullopt;
    for (const auto& node : sinks) {
        if (!node.is_object() || !node.contains("name") || node["name"] != sink) continue;
        if (!node.contains("properties")) return std::nullopt;
        const auto& props = node["properties"];
        auto card = intProperty(props, "alsa.card");
        if (!card) return std::nullopt;
        return std::pair{*card, intProperty(props, "alsa.device").value_or(0)};
    }
    return std::nullopt;
}

std::optional<DeviceRate> probe(const Config& config) {
    switch (config.outputMode) {
        case OutputMode::Exclusive: {
            auto device = alsa_devices::find(config.exclusiveDevice);
            if (!device) return std::nullopt;
            static const std::regex dev_re(R"(DEV=(\d+))");
            std::smatch m;
            std::optional<int> dev;
            if (std::regex_search(device->id, m, dev_re)) dev = toInt(m.str(1));
            return read(device->card, dev.value_or(0));
        }
        case OutputMode::Shared: {
            auto sink = runCommand({"pactl", "get-default-sink"});
            auto json = runCommand({"pactl", "-f", "json", "list", "sinks"});
            if (!sink || !json) return std::nullopt;
            auto card = sinkCard(*json, trim(*sink));
            if (!card) return std::nullopt;
            return read(card->first, card->second);
        }
    }
    return std::nullopt;
}

}  // namespace apollo::services::hw_params
