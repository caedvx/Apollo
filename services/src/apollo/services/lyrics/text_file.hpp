// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace apollo::services {

/// The whole file, or nullopt when it is missing or unreadable.
std::optional<std::string> readTextFile(const std::filesystem::path& file);

/// Writes `<file>.tmp`, then renames it over `file`, creating the directory first. Throws ApiError on failure.
void writeTextFileAtomically(const std::filesystem::path& file, std::string_view text);

}  // namespace apollo::services
