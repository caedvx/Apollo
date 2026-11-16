// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace apollo::services {

/// Writes `<file>.tmp`, then renames it over `file`, so readers see the old or the new content, never half.
/// Creates missing parent directories. Throws std::filesystem::filesystem_error or std::runtime_error.
void writeFileAtomically(const std::filesystem::path& file, std::string_view text);

/// The whole file, or nullopt when it can't be read.
std::optional<std::string> readTextFile(const std::filesystem::path& file);

}  // namespace apollo::services
