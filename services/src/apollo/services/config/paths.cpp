// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/config/paths.hpp"

#include <QByteArray>
#include <QtGlobal>
#include <string>

namespace apollo::services {

namespace {

std::filesystem::path home() { return std::filesystem::path(qgetenv("HOME").toStdString()); }

/// The XDG variable when set and not blank, else `~/<fallback>`.
std::filesystem::path xdgBase(const char* variable, const char* fallback) {
    const auto value = qgetenv(variable).trimmed();
    if (!value.isEmpty()) return std::filesystem::path(qgetenv(variable).toStdString());
    return home() / fallback;
}

}  // namespace

std::filesystem::path configDir() { return xdgBase("XDG_CONFIG_HOME", ".config") / "apollo"; }
std::filesystem::path cacheDir() { return xdgBase("XDG_CACHE_HOME", ".cache") / "apollo"; }
std::filesystem::path legacyConfigDir() { return xdgBase("XDG_CONFIG_HOME", ".config") / "apollo"; }
std::filesystem::path legacyCacheDir() { return home() / ".cache" / "apollo"; }

DataDirs currentDirs() { return {configDir(), cacheDir()}; }
DataDirs legacyDirs() { return {legacyConfigDir(), legacyCacheDir()}; }

}  // namespace apollo::services
