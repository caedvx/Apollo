// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <string>

#include <QTemporaryDir>

#include "apollo/model/models.hpp"
#include "apollo/services/config/atomic_file.hpp"

namespace apollo::test {

/// A song as the the old app tests built them: artist "a", 100 s, no MusicBrainz id.
inline Song song(const std::string& id, const std::string& title = "", const std::string& artist = "a",
                 int durationSec = 100) {
    Song s;
    s.id = id;
    s.title = title.empty() ? id : title;
    s.artist = artist;
    s.durationSec = durationSec;
    return s;
}

inline std::filesystem::path dataFile(const std::string& name) {
    return std::filesystem::path(APOLLO_TEST_DATA_DIR) / name;
}

/// A golden file's bytes.
inline std::string data(const std::string& name) { return services::readTextFile(dataFile(name)).value_or("?"); }

inline std::filesystem::path pathOf(const QTemporaryDir& dir) { return dir.path().toStdString(); }

}  // namespace apollo::test
