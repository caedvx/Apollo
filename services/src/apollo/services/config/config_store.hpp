// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <string>

#include "apollo/services/config/config.hpp"

namespace apollo::services {

/// `<dir>/config.json`. Missing or unreadable file (bad JSON, wrong type, unknown enum name) gives defaults;
/// unknown keys are ignored, missing keys take their defaults. A non-empty unreadable file is first copied to
/// `config.json.bad` (unless one exists), so the next save doesn't lose it.
Config loadConfig(const std::filesystem::path& dir);

/// Writes every key, pretty-printed like the old app, through config.json.tmp. Throws on I/O failure.
void saveConfig(const std::filesystem::path& dir, const Config& config);

/// The exact text saveConfig writes.
std::string configToJson(const Config& config);

}  // namespace apollo::services
