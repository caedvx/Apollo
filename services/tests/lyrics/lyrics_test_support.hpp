// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <QTemporaryDir>

#include "apollo/lyrics/lyrics.hpp"
#include "apollo/model/models.hpp"

namespace apollo::test {

inline Song song(const std::string& id) {
    Song s;
    s.id = id;
    s.title = "t";
    return s;
}

inline Lyrics wordLyrics(const std::string& text) {
    return Lyrics{true, {LyricLine{0, text, std::vector<Word>{{0, 500, text}}}}};
}

inline std::filesystem::path dataFile(const std::string& name) {
    return std::filesystem::path(APOLLO_TEST_DATA_DIR) / name;
}

inline std::filesystem::path pathOf(const QTemporaryDir& dir) { return dir.path().toStdString(); }

}  // namespace apollo::test
