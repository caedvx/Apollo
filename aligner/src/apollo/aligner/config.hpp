// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <stdexcept>
#include <string>

namespace apollo::aligner {

/// `~/.config/apollo/aligner.json`; unknown fields are ignored. `models` is optional: an empty value means the
/// caller's default.
struct AlignerConfig {
    std::string serverUrl = "http://localhost:4533";
    std::string user;
    int port = 4534;
    std::string models;
    bool operator==(const AlignerConfig&) const = default;
};

struct ConfigError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

/// Throws ConfigError when the file is missing or unreadable, `user` is missing or blank, or `port` is outside
/// 1-65535.
AlignerConfig loadConfig(const std::filesystem::path& path);

}  // namespace apollo::aligner
