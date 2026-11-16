// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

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

    bool hasWords() const;
    /// Index of the line playing at positionMs; -1 before the first line.
    int indexAt(std::int64_t positionMs) const;
    LyricPosition positionAt(std::int64_t positionMs) const;
    bool operator==(const Lyrics&) const = default;
};

/// Splits on ASCII whitespace, dropping empty pieces.
std::vector<std::string> tokens(std::string_view text);

void to_json(nlohmann::json& j, const Word& w);
void from_json(const nlohmann::json& j, Word& w);
void to_json(nlohmann::json& j, const LyricLine& l);
void from_json(const nlohmann::json& j, LyricLine& l);
void to_json(nlohmann::json& j, const Lyrics& l);
void from_json(const nlohmann::json& j, Lyrics& l);

}  // namespace apollo
