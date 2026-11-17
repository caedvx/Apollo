// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/config/paths.hpp"

#include <pwd.h>
#include <unistd.h>

#include <QByteArray>
#include <QtGlobal>
#include <stdexcept>
#include <string>
#include <vector>

namespace apollo::services {

namespace {

/// $HOME, else the home directory in the user database; never a relative path.
std::filesystem::path home() {
    const auto fromEnv = qgetenv("HOME").toStdString();
    if (!fromEnv.empty()) return fromEnv;

    const long sizeHint = ::sysconf(_SC_GETPW_R_SIZE_MAX);
    std::vector<char> buffer(sizeHint > 0 ? static_cast<std::size_t>(sizeHint) : 16384);
    passwd entry{};
    passwd* found = nullptr;
    if (::getpwuid_r(::getuid(), &entry, buffer.data(), buffer.size(), &found) == 0 && found && found->pw_dir &&
        found->pw_dir[0] != '\0') {
        return found->pw_dir;
    }
    throw std::runtime_error("Cannot find the home directory: HOME is not set and the user has no entry");
}

/// The XDG variable when set and not blank, else `~/<fallback>`.
std::filesystem::path xdgBase(const char* variable, const char* fallback) {
    const auto value = qgetenv(variable).trimmed();
    if (!value.isEmpty()) return std::filesystem::path(qgetenv(variable).toStdString());
    return home() / fallback;
}

}  // namespace

// "apollo" while the C++ app runs next to the the old app one; "apollo" after the switch (CMake APOLLO_SIDE_BY_SIDE).
#ifndef APOLLO_DATA_DIR_NAME
#define APOLLO_DATA_DIR_NAME "apollo"
#endif

std::filesystem::path configDir() { return xdgBase("XDG_CONFIG_HOME", ".config") / APOLLO_DATA_DIR_NAME; }
std::filesystem::path cacheDir() { return xdgBase("XDG_CACHE_HOME", ".cache") / APOLLO_DATA_DIR_NAME; }
std::filesystem::path legacyConfigDir() { return xdgBase("XDG_CONFIG_HOME", ".config") / "apollo"; }
std::filesystem::path legacyCacheDir() { return home() / ".cache" / "apollo"; }

DataDirs currentDirs() { return {configDir(), cacheDir()}; }
DataDirs legacyDirs() { return {legacyConfigDir(), legacyCacheDir()}; }

}  // namespace apollo::services
