// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/lyrics/lrc.hpp"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <vector>

namespace apollo::lrc {

namespace {

constexpr std::int64_t OPEN = -1;

struct Tag {
    std::size_t begin;  // index of the opening bracket
    std::size_t end;    // one past the closing bracket
    std::int64_t ms;
};

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

// Reads 1..maxDigits digits at pos; returns the value and advances pos.
std::optional<std::int64_t> digits(std::string_view s, std::size_t& pos, std::size_t maxDigits, std::size_t* count = nullptr) {
    std::size_t n = 0;
    while (pos + n < s.size() && n < maxDigits && isDigit(s[pos + n])) ++n;
    if (n == 0) return std::nullopt;
    std::int64_t v = 0;
    std::from_chars(s.data() + pos, s.data() + pos + n, v);
    pos += n;
    if (count) *count = n;
    return v;
}

// Matches open mm:ss[.xx] close at pos (open/close are '[' ']' or '<' '>').
std::optional<Tag> matchTag(std::string_view s, std::size_t pos, char open, char close) {
    std::size_t p = pos;
    if (p >= s.size() || s[p] != open) return std::nullopt;
    ++p;
    auto min = digits(s, p, 3);
    if (!min || p >= s.size() || s[p] != ':') return std::nullopt;
    ++p;
    auto sec = digits(s, p, 2);
    if (!sec) return std::nullopt;
    std::int64_t ms = 0;
    if (p < s.size() && (s[p] == '.' || s[p] == ':')) {
        ++p;
        std::size_t n = 0;
        auto frac = digits(s, p, 3, &n);
        if (!frac) return std::nullopt;
        ms = n == 1 ? *frac * 100 : n == 2 ? *frac * 10 : *frac;
    }
    if (p >= s.size() || s[p] != close) return std::nullopt;
    return Tag{pos, p + 1, *min * 60'000 + *sec * 1'000 + ms};
}

std::vector<Tag> findTags(std::string_view s, char open, char close) {
    std::vector<Tag> tags;
    std::size_t i = 0;
    while (i < s.size()) {
        if (auto t = matchTag(s, i, open, close)) {
            tags.push_back(*t);
            i = t->end;
        } else {
            ++i;
        }
    }
    return tags;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
    while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
    return s;
}

std::string collapseSpaces(std::string_view s) {
    std::string out;
    bool inSpace = false;
    for (char c : s) {
        if (isSpace(c)) {
            if (!inSpace) out += ' ';
            inSpace = true;
        } else {
            out += c;
            inSpace = false;
        }
    }
    return out;
}

std::optional<std::vector<Word>> parseWords(std::string_view rest) {
    auto tags = findTags(rest, '<', '>');
    if (tags.empty()) return std::nullopt;
    std::vector<Word> words;
    for (std::size_t i = 0; i < tags.size(); ++i) {
        const Tag& t = tags[i];
        std::size_t end = i + 1 < tags.size() ? tags[i + 1].begin : rest.size();
        auto text = trim(rest.substr(t.end, end - t.end));
        if (text.empty()) {
            if (!words.empty() && words.back().endMs == OPEN) words.back().endMs = t.ms;
        } else {
            words.push_back(Word{t.ms, OPEN, std::string(text)});
        }
    }
    for (std::size_t i = 0; i + 1 < words.size(); ++i)
        if (words[i].endMs == OPEN) words[i].endMs = words[i + 1].startMs;
    if (words.empty()) return std::nullopt;
    return words;
}

// Splits on \n, \r\n and \r, keeping a trailing empty line like the old app's lines().
std::vector<std::string_view> splitLines(std::string_view text) {
    std::vector<std::string_view> out;
    std::size_t start = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n' || text[i] == '\r') {
            out.push_back(text.substr(start, i - start));
            if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            start = i + 1;
        }
    }
    out.push_back(text.substr(start));
    return out;
}

}  // namespace

Lyrics parse(std::string_view text) {
    std::vector<LyricLine> lines;
    for (std::string_view raw : splitLines(text)) {
        auto stamps = findTags(raw, '[', ']');
        if (stamps.empty()) continue;
        auto rest = raw.substr(stamps.back().end);
        std::string noTags;
        {
            auto wordTags = findTags(rest, '<', '>');
            std::size_t last = 0;
            for (const Tag& t : wordTags) {
                noTags.append(rest.substr(last, t.begin - last));
                last = t.end;
            }
            noTags.append(rest.substr(last));
        }
        std::string display = collapseSpaces(trim(noTags));
        auto words = stamps.size() == 1 ? parseWords(rest) : std::nullopt;
        for (const Tag& m : stamps) lines.push_back(LyricLine{m.ms, display, words});
    }
    std::ranges::stable_sort(lines, {}, &LyricLine::startMs);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        auto& w = lines[i].words;
        if (!w || w->back().endMs != OPEN) continue;
        std::int64_t start = w->back().startMs;
        std::int64_t next = i + 1 < lines.size() ? *lines[i + 1].startMs : start;
        w->back().endMs = std::max(next, start);
    }
    return Lyrics{true, std::move(lines)};
}

Lyrics plain(std::string_view text) {
    Lyrics out{false, {}};
    for (std::string_view line : splitLines(text))
        out.lines.push_back(LyricLine{std::nullopt, std::string(trim(line)), std::nullopt});
    return out;
}

}  // namespace apollo::lrc
