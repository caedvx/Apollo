// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/config/importer.hpp"

#include <QDateTime>
#include <QString>

#include <system_error>
#include <vector>

#include "apollo/error.hpp"
#include "apollo/services/config/atomic_file.hpp"

namespace apollo::services {

namespace fs = std::filesystem;

namespace {

/// One of the two target dirs, with where its replaced files are kept.
struct Target {
    fs::path dir;
    fs::path backupDir;
    int backedUp = 0;
};

/// `import-backup-<yyyyMMdd-HHmmss>`, with "-2", "-3"... when an import in the same second already used it.
std::string backupName(const DataDirs& to) {
    const auto stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")).toStdString();
    std::string name = "import-backup-" + stamp;
    std::error_code ec;
    for (int n = 2; fs::exists(to.config / name, ec) || fs::exists(to.cache / name, ec); ++n) {
        name = "import-backup-" + stamp + "-" + std::to_string(n);
    }
    return name;
}

/// Copies `from` over `relative` in the target; a file already there is first copied to the backup dir.
void replaceFile(const fs::path& from, Target& target, const fs::path& relative) {
    const auto to = target.dir / relative;
    if (fs::exists(to)) {
        const auto backup = target.backupDir / relative;
        fs::create_directories(backup.parent_path());
        fs::copy_file(to, backup, fs::copy_options::overwrite_existing);
        ++target.backedUp;
    }
    const auto text = readTextFile(from);
    if (!text) throw ApiError{"cannot read " + from.string()};
    writeFileAtomically(to, *text);
}

int replaceDir(const fs::path& from, Target& target, const fs::path& relative) {
    int files = 0;
    for (const auto& entry : fs::recursive_directory_iterator(from)) {
        if (!entry.is_regular_file()) continue;
        replaceFile(entry.path(), target, relative / fs::relative(entry.path(), from));
        ++files;
    }
    return files;
}

std::string plural(int n) { return std::to_string(n) + (n == 1 ? " file" : " files"); }

/// Imports one file or directory; returns its summary part, or "" when there was nothing to copy.
std::string importItem(const fs::path& fromDir, Target& target, std::string_view name) {
    const auto from = fromDir / name;
    const std::string label{name};
    std::error_code ec;
    try {
        if (fs::is_regular_file(from, ec)) {
            replaceFile(from, target, name);
            return label;
        }
        if (fs::is_directory(from, ec)) return label + " (" + plural(replaceDir(from, target, name)) + ")";
    } catch (const fs::filesystem_error& e) {
        return label + " failed: " + e.code().message();
    } catch (const ApiError& e) {
        return label + " failed: " + e.what();
    }
    return {};
}

}  // namespace

bool isFirstLaunch(const DataDirs& to) {
    std::error_code ec;
    return !fs::exists(to.config / CONFIG_FILE, ec);
}

std::string importLegacy(const DataDirs& from, const DataDirs& to) {
    // After the switch-over the app lives in the old app's own folders: nothing to copy onto itself.
    if (from.config == to.config && from.cache == to.cache) return "Nothing to import";
    const auto backup = backupName(to);
    Target config{to.config, to.config / backup};
    Target cache{to.cache, to.cache / backup};

    std::vector<std::string> parts;
    auto add = [&](const fs::path& fromDir, Target& target, std::string_view name) {
        if (auto part = importItem(fromDir, target, name); !part.empty()) parts.push_back(std::move(part));
    };
    add(from.config, config, CONFIG_FILE);
    add(from.config, config, EQ_DIR);
    add(from.cache, cache, TASTE_FILE);
    add(from.cache, cache, ARTISTS_FILE);
    add(from.cache, cache, COVERS_DIR);
    add(from.cache, cache, LYRICS_DIR);
    add(from.cache, cache, WORD_LYRICS_DIR);
    if (parts.empty()) return "Nothing to import";
    std::string summary = "Imported ";
    for (std::size_t i = 0; i < parts.size(); ++i) summary += (i ? ", " : "") + parts[i];
    if (const int replaced = config.backedUp + cache.backedUp; replaced > 0) {
        summary += "; replaced " + plural(replaced) + ", old copies in " + backup;
    }
    return summary;
}

}  // namespace apollo::services
