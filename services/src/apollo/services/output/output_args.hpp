// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "apollo/services/config/config.hpp"

namespace apollo::services {

/// What the hardware is really running at, read from /proc/asound (see hw_params.hpp).
struct DeviceRate {
    std::optional<int> rate;
    std::optional<std::string> format;
    bool operator==(const DeviceRate&) const = default;
};

/// mpv command-line style options for the output mode: PipeWire when shared, the ALSA device held exclusively
/// otherwise.
std::vector<std::string> outputArgs(const Config& config);

/// 44100 -> "44.1 kHz", 48000 -> "48 kHz".
std::string formatKhz(int hz);

/// The error to show when exclusive output can't play the file's rate natively, else nullopt.
std::optional<std::string> exclusiveRateError(std::optional<int> fileRate, std::optional<int> deviceRate,
                                              const std::string& label);

}  // namespace apollo::services
