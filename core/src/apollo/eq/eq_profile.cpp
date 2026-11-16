// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/eq/eq_profile.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <regex>

namespace apollo {

std::string_view code(FilterType type) {
    switch (type) {
        case FilterType::Peak: return "PK";
        case FilterType::LowShelf: return "LSC";
        case FilterType::HighShelf: return "HSC";
    }
    return "PK";
}

namespace {

// Rounds to 6 decimals and strips trailing zeros; never scientific notation.
std::string plain(double x) {
    double v = x * 1'000'000;
    if (std::isnan(v)) v = 0.0;
    v = std::clamp(v, -9.0e18, 9.0e18);
    const long long scaled = std::llrint(v);
    const unsigned long long mag = static_cast<unsigned long long>(scaled < 0 ? -scaled : scaled);
    std::string frac = std::to_string(mag % 1'000'000);
    frac.insert(0, 6 - frac.size(), '0');
    while (!frac.empty() && frac.back() == '0') frac.pop_back();
    std::string out = scaled < 0 ? "-" : "";
    out += std::to_string(mag / 1'000'000);
    if (!frac.empty()) out += "." + frac;
    return out;
}

void appendChannel(std::string& out, const EqChannel& c) {
    out += "Preamp: " + plain(c.preampDb) + " dB\n";
    int i = 1;
    for (const auto& f : c.filters) {
        out += "Filter " + std::to_string(i++) + ": " + (f.enabled ? "ON" : "OFF") + " " +
               std::string(code(f.type)) + " Fc " + plain(f.fc) + " Hz Gain " + plain(f.gainDb) +
               " dB Q " + plain(f.q) + "\n";
    }
}

std::vector<std::string> splitLines(std::string_view text) {
    std::vector<std::string> lines;
    std::string cur;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch == '\n' || ch == '\r') {
            if (ch == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            lines.push_back(std::move(cur));
            cur.clear();
        } else {
            cur += ch;
        }
    }
    lines.push_back(std::move(cur));
    return lines;
}

// strtod never throws: overflow gives infinity and underflow gives 0, like the old app's toDouble().
double toDouble(const std::string& s) { return std::strtod(s.c_str(), nullptr); }

std::string trim(const std::string& s) {
    auto space = [](unsigned char c) { return std::isspace(c) != 0; };
    auto b = std::find_if_not(s.begin(), s.end(), space);
    auto e = std::find_if_not(s.rbegin(), std::make_reverse_iterator(b), space).base();
    return std::string(b, e);
}

std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

std::string EqProfile::toText() const {
    std::string out;
    if (!right) {
        appendChannel(out, left);
    } else {
        out += "Channel: L\n";
        appendChannel(out, left);
        out += "Channel: R\n";
        appendChannel(out, *right);
    }
    return out;
}

std::optional<EqProfile> EqProfile::parse(std::string_view text, std::string name) {
    static const std::regex preampRe(R"(^Preamp:\s*([-+]?\d+(?:\.\d+)?)\s*dB)",
                                     std::regex::ECMAScript | std::regex::icase);
    static const std::regex filterRe(
        R"(^Filter\s*\d*:\s*(ON|OFF)\s+(\w+)\s+Fc\s+(\d+(?:\.\d+)?)\s*Hz\s+Gain\s+([-+]?\d+(?:\.\d+)?)\s*dB\s+Q\s+(\d+(?:\.\d+)?)\s*$)",
        std::regex::ECMAScript | std::regex::icase);
    static const std::regex channelRe(R"(^Channel:\s*(.+)$)",
                                      std::regex::ECMAScript | std::regex::icase);

    bool toLeft = true, toRight = true, perEar = false;
    double leftPre = 0.0, rightPre = 0.0;
    std::vector<EqFilter> left, right;

    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);

    for (const auto& raw : splitLines(text)) {
        const std::string line = trim(raw);
        std::smatch m;

        if (std::regex_search(line, m, channelRe)) {
            const std::string spec = upper(m[1].str());
            std::vector<std::string> parts;
            std::string cur;
            for (char c : spec) {
                if (std::isspace(static_cast<unsigned char>(c))) {
                    parts.push_back(std::move(cur));
                    cur.clear();
                } else {
                    cur += c;
                }
            }
            parts.push_back(std::move(cur));
            auto has = [&](const char* s) { return std::ranges::find(parts, s) != parts.end(); };
            toLeft = has("L") || has("ALL");
            toRight = has("R") || has("ALL");
            if (toLeft != toRight) perEar = true;
            continue;
        }

        if (std::regex_search(line, m, preampRe)) {
            const double v = toDouble(m[1].str());
            if (std::abs(v) > MAX_GAIN_DB) return std::nullopt;
            if (toLeft) leftPre = v;
            if (toRight) rightPre = v;
            continue;
        }
        if (upper(line).starts_with("PREAMP")) return std::nullopt;

        if (!std::regex_search(line, m, filterRe)) continue;
        const std::string kind = upper(m[2].str());
        FilterType type;
        if (kind == "PK" || kind == "PEQ") {
            type = FilterType::Peak;
        } else if (kind == "LSC" || kind == "LS" || kind == "LSQ") {
            type = FilterType::LowShelf;
        } else if (kind == "HSC" || kind == "HS" || kind == "HSQ") {
            type = FilterType::HighShelf;
        } else {
            continue;
        }
        if (upper(m[1].str()) == "OFF") continue;
        const double fc = toDouble(m[3].str());
        const double gain = toDouble(m[4].str());
        const double q = toDouble(m[5].str());
        if (!std::isfinite(fc) || !std::isfinite(q) || fc < MIN_FC_HZ || q < 0.01 ||
            std::abs(gain) > MAX_GAIN_DB)
            continue;
        if (type != FilterType::Peak && q > MAX_SHELF_Q) continue;
        const EqFilter f{type, fc, gain, q};
        if (toLeft) left.push_back(f);
        if (toRight) right.push_back(f);
    }

    if (left.size() > MAX_FILTERS || right.size() > MAX_FILTERS) return std::nullopt;
    if (left.empty() && right.empty()) return std::nullopt;
    return EqProfile{newId(), std::move(name), EqChannel{leftPre, std::move(left)},
                     perEar ? std::optional<EqChannel>(EqChannel{rightPre, std::move(right)})
                            : std::nullopt};
}

std::string EqProfile::newId() {
    thread_local std::mt19937_64 rng{std::random_device{}()};
    std::uint64_t hi = rng();
    std::uint64_t lo = rng();
    hi = (hi & 0xFFFFFFFFFFFF0FFFULL) | 0x0000000000004000ULL;
    lo = (lo & 0x3FFFFFFFFFFFFFFFULL) | 0x8000000000000000ULL;
    char buf[37];
    std::snprintf(buf, sizeof buf, "%08x-%04x-%04x-%04x-%012llx",
                  static_cast<unsigned>(hi >> 32), static_cast<unsigned>((hi >> 16) & 0xFFFF),
                  static_cast<unsigned>(hi & 0xFFFF), static_cast<unsigned>(lo >> 48),
                  static_cast<unsigned long long>(lo & 0xFFFFFFFFFFFFULL));
    return buf;
}

}  // namespace apollo
