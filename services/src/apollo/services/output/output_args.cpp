// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/output/output_args.hpp"

namespace apollo::services {

std::vector<std::string> outputArgs(const Config& config) {
    if (config.outputMode == OutputMode::Shared) return {"--ao=pipewire"};
    return {"--ao=alsa", "--audio-device=alsa/" + config.exclusiveDevice, "--audio-exclusive=yes"};
}

std::string formatKhz(int hz) {
    if (hz % 1000 == 0) return std::to_string(hz / 1000) + " kHz";
    int tenths = hz / 100;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " kHz";
}

std::optional<std::string> exclusiveRateError(std::optional<int> fileRate, std::optional<int> deviceRate,
                                              const std::string& label) {
    if (!fileRate || !deviceRate || *fileRate == *deviceRate) return std::nullopt;
    return label + " can't play " + formatKhz(*fileRate) + " natively";
}

}  // namespace apollo::services
