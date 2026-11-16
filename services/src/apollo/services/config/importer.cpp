// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/config/importer.hpp"

#include <system_error>
#include <vector>

namespace apollo::services {

namespace fs = std::filesystem;

namespace {

/// Copies through `<name>.tmp` so a crash never leaves a half-written file under the real name.
void copyFile(const fs::path& from, const fs::path& to) {
    fs::create_directories(to.parent_path());
    auto tmp = to;
    tmp += ".tmp";
    fs::copy_file(from, tmp, fs::copy_options::overwrite_existing);
    fs::rename(tmp, to);
}

int copyDir(const fs::path& from, const fs::path& to) {
    int files = 0;
    for (const auto& entry : fs::recursive_directory_iterator(from)) {
        if (!entry.is_regular_file()) continue;
        copyFile(entry.path(), to / fs::relative(entry.path(), from));
        ++files;
    }
    return files;
}

std::string plural(int n) { return std::to_string(n) + (n == 1 ? " file" : " files"); }

/// Imports one file or directory; returns its summary part, or "" when there was nothing to copy.
std::string importItem(const fs::path& fromDir, const fs::path& toDir, std::string_view name) {
    const auto from = fromDir / name;
    const auto to = toDir / name;
    const std::string label{name};
    std::error_code ec;
    try {
        if (fs::is_regular_file(from, ec)) {
            copyFile(from, to);
            return label;
        }
        if (fs::is_directory(from, ec)) return label + " (" + plural(copyDir(from, to)) + ")";
    } catch (const fs::filesystem_error& e) {
        return label + " failed: " + e.code().message();
    }
    return {};
}

}  // namespace

bool isFirstLaunch(const DataDirs& to) {
    std::error_code ec;
    return !fs::exists(to.config / CONFIG_FILE, ec);
}

std::string importLegacy(const DataDirs& from, const DataDirs& to) {
    std::vector<std::string> parts;
    auto add = [&](const fs::path& fromDir, const fs::path& toDir, std::string_view name) {
        if (auto part = importItem(fromDir, toDir, name); !part.empty()) parts.push_back(std::move(part));
    };
    add(from.config, to.config, CONFIG_FILE);
    add(from.config, to.config, EQ_DIR);
    add(from.cache, to.cache, TASTE_FILE);
    add(from.cache, to.cache, ARTISTS_FILE);
    add(from.cache, to.cache, COVERS_DIR);
    add(from.cache, to.cache, LYRICS_DIR);
    add(from.cache, to.cache, WORD_LYRICS_DIR);
    if (parts.empty()) return "Nothing to import";
    std::string summary = "Imported ";
    for (std::size_t i = 0; i < parts.size(); ++i) summary += (i ? ", " : "") + parts[i];
    return summary;
}

}  // namespace apollo::services
