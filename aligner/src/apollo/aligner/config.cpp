// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/config.hpp"

#include <QString>

#include <nlohmann/json.hpp>

#include "apollo/services/config/atomic_file.hpp"

namespace apollo::aligner {

AlignerConfig loadConfig(const std::filesystem::path& path) {
    const auto text = services::readTextFile(path);
    if (!text) throw ConfigError("no config at " + path.string());

    AlignerConfig config;
    try {
        const nlohmann::json json = nlohmann::json::parse(*text);
        config.serverUrl = json.value("serverUrl", config.serverUrl);
        json.at("user").get_to(config.user);
        config.port = json.value("port", config.port);
        json.at("tool").get_to(config.tool);
        json.at("script").get_to(config.script);
    } catch (const nlohmann::json::exception& e) {
        throw ConfigError("unreadable config " + path.string() + ": " + e.what());
    }
    if (QString::fromStdString(config.user).trimmed().isEmpty()) {
        throw ConfigError("config " + path.string() + ": user is blank");
    }
    if (config.port < 1 || config.port > 65535) {
        throw ConfigError("config " + path.string() + ": bad port " + std::to_string(config.port));
    }
    return config;
}

}  // namespace apollo::aligner
