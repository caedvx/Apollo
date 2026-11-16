// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace apollo::services {

/// Runs `cmd` (program then arguments) and returns stdout+stderr, or nullopt when it can't start, takes over
/// 5 s or exits non-zero.
std::optional<std::string> runCommand(const std::vector<std::string>& cmd);

}  // namespace apollo::services
