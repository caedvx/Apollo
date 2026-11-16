// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/lyrics/lyrics.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

namespace apollo {

namespace {

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

}  // namespace

std::vector<std::string> tokens(std::string_view text) {
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && isSpace(text[i])) ++i;
        std::size_t start = i;
        while (i < text.size() && !isSpace(text[i])) ++i;
        if (i > start) out.emplace_back(text.substr(start, i - start));
    }
    return out;
}

bool Lyrics::hasWords() const {
    return std::ranges::any_of(lines, [](const LyricLine& l) { return l.words.has_value(); });
}

int Lyrics::indexAt(std::int64_t positionMs) const {
    if (!synced) return -1;
    int found = -1;
    for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
        const auto& start = lines[i].startMs;
        if (!start) continue;
        if (*start <= positionMs) found = i;
        else break;
    }
    return found;
}

LyricPosition Lyrics::positionAt(std::int64_t positionMs) const {
    int line = indexAt(positionMs);
    if (line < 0) return {line, -1, 0.0f};
    const auto& words = lines[line].words;
    if (!words || words->empty()) return {line, -1, 0.0f};
    int word = -1;
    for (int i = 0; i < static_cast<int>(words->size()); ++i) {
        if ((*words)[i].startMs <= positionMs) word = i;
        else break;
    }
    if (word < 0) return {line, -1, 0.0f};
    const Word& w = (*words)[word];
    std::int64_t span = w.endMs - w.startMs;
    float progress = (span <= 0 || positionMs >= w.endMs)
                         ? 1.0f
                         : static_cast<float>(positionMs - w.startMs) / static_cast<float>(span);
    return {line, word, progress};
}

void to_json(nlohmann::json& j, const Word& w) {
    j = nlohmann::json{{"startMs", w.startMs}, {"endMs", w.endMs}, {"text", w.text}};
}

void from_json(const nlohmann::json& j, Word& w) {
    j.at("startMs").get_to(w.startMs);
    j.at("endMs").get_to(w.endMs);
    j.at("text").get_to(w.text);
}

// startMs is always written (null when unsynced); words is omitted when absent.
void to_json(nlohmann::json& j, const LyricLine& l) {
    j = nlohmann::json{{"startMs", nullptr}, {"text", l.text}};
    if (l.startMs) j["startMs"] = *l.startMs;
    if (l.words) j["words"] = *l.words;
}

void from_json(const nlohmann::json& j, LyricLine& l) {
    l.startMs.reset();
    l.words.reset();
    if (auto it = j.find("startMs"); it != j.end() && !it->is_null()) l.startMs = it->get<std::int64_t>();
    j.at("text").get_to(l.text);
    if (auto it = j.find("words"); it != j.end() && !it->is_null()) l.words = it->get<std::vector<Word>>();
}

void to_json(nlohmann::json& j, const Lyrics& l) {
    j = nlohmann::json{{"synced", l.synced}, {"lines", l.lines}};
}

void from_json(const nlohmann::json& j, Lyrics& l) {
    j.at("synced").get_to(l.synced);
    j.at("lines").get_to(l.lines);
}

}  // namespace apollo
