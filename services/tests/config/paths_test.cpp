// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QByteArray>
#include <QtGlobal>
#include <optional>
#include <pwd.h>
#include <unistd.h>

#include "apollo/services/config/paths.hpp"

using namespace apollo::services;

namespace {

/// Sets (or, with nullptr, unsets) an environment variable for one test and puts the old value back afterwards.
class EnvOverride {
public:
    EnvOverride(const char* name, const char* value) : name_(name) {
        if (qEnvironmentVariableIsSet(name)) old_ = qgetenv(name);
        if (value) qputenv(name, value);
        else qunsetenv(name);
    }
    ~EnvOverride() {
        if (old_) qputenv(name_, *old_);
        else qunsetenv(name_);
    }
    EnvOverride(const EnvOverride&) = delete;
    EnvOverride& operator=(const EnvOverride&) = delete;

private:
    const char* name_;
    std::optional<QByteArray> old_;
};

}  // namespace

TEST_CASE("XDG dirs win when set", "[paths]") {
    EnvOverride home("HOME", "/h");
    EnvOverride config("XDG_CONFIG_HOME", "/x/config");
    EnvOverride cache("XDG_CACHE_HOME", "/x/cache");
    REQUIRE(configDir() == "/x/config/apollo");
    REQUIRE(cacheDir() == "/x/cache/apollo");
    REQUIRE(legacyConfigDir() == "/x/config/apollo");
    REQUIRE(legacyCacheDir() == "/h/.cache/apollo");
}

TEST_CASE("blank XDG dirs fall back to HOME", "[paths]") {
    EnvOverride home("HOME", "/h");
    EnvOverride config("XDG_CONFIG_HOME", "  ");
    EnvOverride cache("XDG_CACHE_HOME", "");
    REQUIRE(currentDirs().config == "/h/.config/apollo");
    REQUIRE(currentDirs().cache == "/h/.cache/apollo");
    REQUIRE(legacyDirs().config == "/h/.config/apollo");
    REQUIRE(legacyDirs().cache == "/h/.cache/apollo");
}

TEST_CASE("unset HOME falls back to the user database", "[paths]") {
    EnvOverride home("HOME", nullptr);
    EnvOverride config("XDG_CONFIG_HOME", nullptr);
    EnvOverride cache("XDG_CACHE_HOME", nullptr);
    const passwd* user = getpwuid(getuid());
    REQUIRE(user);
    const std::filesystem::path userHome = user->pw_dir;
    REQUIRE(configDir() == userHome / ".config" / "apollo");
    REQUIRE(legacyCacheDir() == userHome / ".cache" / "apollo");
    REQUIRE(configDir().is_absolute());
}
