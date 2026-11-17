// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <stdexcept>
#include <string>

namespace apollo::aligner {

/// `~/.config/apollo/aligner.json`, shared with the old service; unknown fields are ignored.
struct AlignerConfig {
    std::string serverUrl = "http://localhost:4533";
    std::string user;
    int port = 4534;
    std::string tool;
    std::string script;
    bool operator==(const AlignerConfig&) const = default;
};

struct ConfigError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

/// Throws ConfigError when the file is missing or unreadable, `user`, `tool` or `script` is missing, `user` is
/// blank or `port` is outside 1-65535.
AlignerConfig loadConfig(const std::filesystem::path& path);

}  // namespace apollo::aligner
