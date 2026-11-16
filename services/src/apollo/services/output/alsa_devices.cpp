// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/output/alsa_devices.hpp"

#include <algorithm>
#include <charconv>
#include <regex>
#include <sstream>

#include "apollo/services/output/run_command.hpp"

namespace apollo::services::alsa_devices {

namespace {
std::string trim(const std::string& s) {
    const auto* space = " \t\r\n\f\v";
    auto first = s.find_first_not_of(space);
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(space) - first + 1);
}

std::optional<int> toInt(const std::string& s) {
    int value = 0;
    auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc{} || end != s.data() + s.size()) return std::nullopt;
    return value;
}
}  // namespace

std::vector<AlsaDevice> parse(std::string_view aplay) {
    static const std::regex line_re(R"(^card (\d+): (\w+) \[([^\]]+)\], device (\d+):)");
    std::vector<AlsaDevice> devices;
    std::istringstream in{std::string(aplay)};
    std::string line;
    while (std::getline(in, line)) {
        std::smatch m;
        std::string trimmed = trim(line);
        if (!std::regex_search(trimmed, m, line_re)) continue;
        auto card = toInt(m.str(1));
        if (!card) continue;
        devices.push_back({"hw:CARD=" + m.str(2) + ",DEV=" + m.str(4), m.str(3), *card});
    }
    return devices;
}

std::vector<AlsaDevice> list() { return parse(runCommand({"aplay", "-l"}).value_or("")); }

std::optional<AlsaDevice> find(const std::string& id) {
    auto devices = list();
    auto it = std::ranges::find(devices, id, &AlsaDevice::id);
    if (it == devices.end()) return std::nullopt;
    return *it;
}

}  // namespace apollo::services::alsa_devices
