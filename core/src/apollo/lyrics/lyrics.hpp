// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace apollo {

struct Word {
    std::int64_t startMs{};
    std::int64_t endMs{};
    std::string text;
    bool operator==(const Word&) const = default;
};

struct LyricLine {
    std::optional<std::int64_t> startMs;
    std::string text;
    std::optional<std::vector<Word>> words;
    bool operator==(const LyricLine&) const = default;
};

struct LyricPosition {
    int line{};
    int word{};
    float wordProgress{};
    bool operator==(const LyricPosition&) const = default;
};

struct Lyrics {
    bool synced{};
    std::vector<LyricLine> lines;
    bool operator==(const Lyrics&) const = default;
};

}  // namespace apollo
