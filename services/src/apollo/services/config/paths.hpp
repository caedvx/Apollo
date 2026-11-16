// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <string_view>

namespace apollo::services {

/// Names inside the config dir.
inline constexpr std::string_view CONFIG_FILE = "config.json";
inline constexpr std::string_view EQ_DIR = "eq";

/// Names inside the cache dir, as the old app laid them out.
inline constexpr std::string_view TASTE_FILE = "taste.json";
inline constexpr std::string_view ARTISTS_FILE = "artists.json";
inline constexpr std::string_view COVERS_DIR = "covers";
inline constexpr std::string_view LYRICS_DIR = "lyrics";
inline constexpr std::string_view WORD_LYRICS_DIR = "word-lyrics";

struct DataDirs {
    std::filesystem::path config;
    std::filesystem::path cache;
};

/// "~" is $HOME, or the user database's home when HOME is unset; each function throws std::runtime_error when
/// neither gives one.

/// `$XDG_CONFIG_HOME/apollo`, or `~/.config/apollo` when it is unset or blank.
std::filesystem::path configDir();
/// `$XDG_CACHE_HOME/apollo`, or `~/.cache/apollo` when it is unset or blank.
std::filesystem::path cacheDir();
/// the old app's config dir: `$XDG_CONFIG_HOME/apollo`, or `~/.config/apollo`.
std::filesystem::path legacyConfigDir();
/// the old app's cache dir. It always used `~/.cache/apollo`, ignoring XDG_CACHE_HOME.
std::filesystem::path legacyCacheDir();

DataDirs currentDirs();
DataDirs legacyDirs();

}  // namespace apollo::services
