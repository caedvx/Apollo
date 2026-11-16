// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "apollo/services/config/config.hpp"
#include "apollo/services/output/output_args.hpp"

/// Reads what the ALSA hardware is really running at from /proc, for an honest bit-perfect badge.
namespace apollo::services::hw_params {

/// A `hw_params` file's rate and format; nullopt when the device is closed.
std::optional<DeviceRate> parse(std::string_view text);
std::optional<DeviceRate> read(int card, int device);
/// (card, device) of the sink named `sink` in `pactl -f json list sinks` output.
std::optional<std::pair<int, int>> sinkCard(std::string_view pactlJson, const std::string& sink);

/// The device behind the current output: the exclusive ALSA card, or the default PipeWire sink's card.
std::optional<DeviceRate> probe(const Config& config);

}  // namespace apollo::services::hw_params
