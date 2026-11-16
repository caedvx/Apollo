// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/eq/eq_json.hpp"

#include <charconv>
#include <cmath>

#include <nlohmann/json.hpp>

namespace apollo {
namespace {

using Json = nlohmann::json;

std::string_view typeName(FilterType type) {
    switch (type) {
        case FilterType::Peak: return "PEAK";
        case FilterType::LowShelf: return "LOW_SHELF";
        case FilterType::HighShelf: return "HIGH_SHELF";
    }
    return "PEAK";
}

std::optional<FilterType> typeFromName(std::string_view name) {
    if (name == "PEAK") return FilterType::Peak;
    if (name == "LOW_SHELF") return FilterType::LowShelf;
    if (name == "HIGH_SHELF") return FilterType::HighShelf;
    return std::nullopt;
}

// the old app's Double.toString: shortest round-trip digits, plain between 1e-3 and 1e7, "1.0E-5" outside, always a '.'.
std::string number(double value) {
    if (value == 0.0) return std::signbit(value) ? "-0.0" : "0.0";
    char buf[64];
    double magnitude = std::fabs(value);
    if (magnitude >= 1e-3 && magnitude < 1e7) {
        auto [end, ec] = std::to_chars(buf, buf + sizeof buf, value, std::chars_format::fixed);
        std::string s(buf, end);
        if (s.find('.') == std::string::npos) s += ".0";
        return s;
    }
    auto [end, ec] = std::to_chars(buf, buf + sizeof buf, value, std::chars_format::scientific);
    std::string s(buf, end);
    std::size_t e = s.find('e');
    std::string mantissa = s.substr(0, e);
    if (mantissa.find('.') == std::string::npos) mantissa += ".0";
    return mantissa + "E" + std::to_string(std::stoi(s.substr(e + 1)));
}

// Same escapes as the JSON library: quote, backslash and control characters; other UTF-8 passes through.
std::string quoted(const std::string& text) { return Json(text).dump(-1, ' ', false, Json::error_handler_t::replace); }

std::string indent(int level) { return std::string(static_cast<std::size_t>(level) * 4, ' '); }

// the JSON library prettyPrint layout, written by hand because nlohmann prints doubles differently ("1e-05", not "1.0E-5").
// encodeDefaults = false, so "enabled" appears only when false.
void writeFilter(std::string& out, const EqFilter& f, int level) {
    std::string in = indent(level + 1);
    out += "{\n";
    out += in + "\"type\": \"" + std::string(typeName(f.type)) + "\",\n";
    out += in + "\"fc\": " + number(f.fc) + ",\n";
    out += in + "\"gainDb\": " + number(f.gainDb) + ",\n";
    out += in + "\"q\": " + number(f.q);
    if (!f.enabled) out += ",\n" + in + "\"enabled\": false";
    out += "\n" + indent(level) + "}";
}

void writeChannel(std::string& out, const EqChannel& c, int level) {
    std::string in = indent(level + 1);
    out += "{\n";
    out += in + "\"preampDb\": " + number(c.preampDb) + ",\n";
    out += in + "\"filters\": ";
    if (c.filters.empty()) {
        out += "[]";
    } else {
        out += "[\n";
        for (std::size_t i = 0; i < c.filters.size(); ++i) {
            out += indent(level + 2);
            writeFilter(out, c.filters[i], level + 2);
            out += i + 1 < c.filters.size() ? ",\n" : "\n";
        }
        out += in + "]";
    }
    out += "\n" + indent(level) + "}";
}

// A literal too big for a double (1e400) parses as infinity, which the JSON library rejects and number() can't print.
std::optional<double> numberField(const Json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_number()) return std::nullopt;
    double value = it->get<double>();
    if (!std::isfinite(value)) return std::nullopt;
    return value;
}

std::optional<EqFilter> filterFromJson(const Json& j) {
    if (!j.is_object()) return std::nullopt;
    auto type = j.find("type");
    if (type == j.end() || !type->is_string()) return std::nullopt;
    auto t = typeFromName(type->get<std::string>());
    auto fc = numberField(j, "fc");
    auto gain = numberField(j, "gainDb");
    auto q = numberField(j, "q");
    if (!t || !fc || !gain || !q) return std::nullopt;
    EqFilter f{*t, *fc, *gain, *q};
    if (auto it = j.find("enabled"); it != j.end()) {
        if (!it->is_boolean()) return std::nullopt;
        f.enabled = it->get<bool>();
    }
    return f;
}

std::optional<EqChannel> channelFromJson(const Json& j) {
    if (!j.is_object()) return std::nullopt;
    auto pre = numberField(j, "preampDb");
    auto filters = j.find("filters");
    if (!pre || filters == j.end() || !filters->is_array()) return std::nullopt;
    EqChannel c{*pre, {}};
    for (const Json& item : *filters) {
        auto f = filterFromJson(item);
        if (!f) return std::nullopt;
        c.filters.push_back(*f);
    }
    return c;
}

}  // namespace

std::string profileToJson(const EqProfile& profile) {
    std::string out = "{\n";
    out += indent(1) + "\"id\": " + quoted(profile.id) + ",\n";
    out += indent(1) + "\"name\": " + quoted(profile.name) + ",\n";
    out += indent(1) + "\"left\": ";
    writeChannel(out, profile.left, 1);
    out += ",\n" + indent(1) + "\"right\": ";
    if (profile.right) {
        writeChannel(out, *profile.right, 1);
    } else {
        out += "null";
    }
    out += "\n}";
    return out;
}

// Unknown keys are ignored; "right" must be present (it may be null), as the JSON library requires for a field with no default.
std::optional<EqProfile> profileFromJson(std::string_view text) {
    Json j = Json::parse(text.begin(), text.end(), nullptr, false);
    if (!j.is_object()) return std::nullopt;
    auto id = j.find("id");
    auto name = j.find("name");
    auto left = j.find("left");
    auto right = j.find("right");
    if (id == j.end() || !id->is_string() || name == j.end() || !name->is_string()) return std::nullopt;
    if (left == j.end() || right == j.end()) return std::nullopt;
    auto l = channelFromJson(*left);
    if (!l) return std::nullopt;
    std::optional<EqChannel> r;
    if (!right->is_null()) {
        r = channelFromJson(*right);
        if (!r) return std::nullopt;
    }
    return EqProfile{id->get<std::string>(), name->get<std::string>(), std::move(*l), std::move(r)};
}

}  // namespace apollo
