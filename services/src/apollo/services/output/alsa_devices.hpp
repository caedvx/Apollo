// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apollo::services {

struct AlsaDevice {
    std::string id;
    std::string label;
    int card = 0;
    bool operator==(const AlsaDevice&) const = default;
};

namespace alsa_devices {

/// Playback devices from `aplay -l` output, as `hw:CARD=<name>,DEV=<n>` ids.
std::vector<AlsaDevice> parse(std::string_view aplay);
std::vector<AlsaDevice> list();
std::optional<AlsaDevice> find(const std::string& id);

}  // namespace alsa_devices
}  // namespace apollo::services
