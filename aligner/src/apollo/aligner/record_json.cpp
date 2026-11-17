// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/record_json.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <system_error>

#include <nlohmann/json.hpp>

namespace apollo::aligner {

namespace {

// nlohmann's default object type sorts keys, and the old app writes them in declaration order, so the JSON is
// assembled by hand: a small writer that only knows what a record contains. Strings still go through nlohmann
// so escaping matches (\" \\ \n and \u00xx for other control characters).
class Writer {
public:
    explicit Writer(Defaults defaults) : defaults_(defaults) {}

    std::string take() { return std::move(out_); }

    void open() { out_ += '{'; first_ = true; }
    void close() { out_ += '}'; first_ = false; }

    void key(std::string_view name) {
        if (!first_) out_ += ',';
        first_ = false;
        quoted(name);
        out_ += ':';
    }

    void quoted(std::string_view text) {
        out_ += nlohmann::json(std::string(text)).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    }

    void field(std::string_view name, std::string_view text) { key(name); quoted(text); }
    void field(std::string_view name, std::int64_t number) { key(name); out_ += std::to_string(number); }
    void field(std::string_view name, bool flag) { key(name); out_ += flag ? "true" : "false"; }
    void null(std::string_view name) { key(name); out_ += "null"; }

    /// A nullable field whose default is null: left out when Omit, written as null when Include.
    bool present(std::string_view name, bool hasValue) {
        if (hasValue) return true;
        if (defaults_ == Defaults::Include) null(name);
        return false;
    }

    void word(const Word& w) {
        open();
        field("startMs", w.startMs);
        field("endMs", w.endMs);
        field("text", w.text);
        close();
    }

    void line(const LyricLine& l) {
        open();
        // startMs has no default in the old app, so it is written even when null.
        if (l.startMs) field("startMs", *l.startMs);
        else null("startMs");
        field("text", l.text);
        if (present("words", l.words.has_value())) {
            key("words");
            list(*l.words, [this](const Word& w) { word(w); });
        }
        close();
    }

    void lyrics(const Lyrics& l) {
        open();
        field("synced", l.synced);
        key("lines");
        list(l.lines, [this](const LyricLine& each) { line(each); });
        close();
    }

    void record(const AlignRecord& r) {
        open();
        field("songId", r.songId);
        field("matchKey", r.matchKey);
        field("sourceHash", r.sourceHash);
        field("status", statusName(r.status));
        if (present("lyrics", r.lyrics.has_value())) {
            key("lyrics");
            lyrics(*r.lyrics);
        }
        if (present("language", r.language.has_value())) field("language", *r.language);
        if (present("meanScore", r.meanScore.has_value())) {
            key("meanScore");
            out_ += javaFloat(*r.meanScore);
        }
        field("version", r.version);
        if (r.alignVersion != 0 || defaults_ == Defaults::Include) field("alignVersion", std::int64_t{r.alignVersion});
        close();
    }

private:
    template <typename T, typename Each>
    void list(const std::vector<T>& items, Each each) {
        out_ += '[';
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i > 0) out_ += ',';
            each(items[i]);
        }
        out_ += ']';
        first_ = false;
    }

    Defaults defaults_;
    std::string out_;
    bool first_ = true;
};

}  // namespace

std::string recordJson(const AlignRecord& record, Defaults defaults) {
    Writer writer(defaults);
    writer.record(record);
    return writer.take();
}

std::string wordsResponseJson(std::string_view status, const std::optional<AlignRecord>& record) {
    Writer writer(Defaults::Include);
    writer.open();
    writer.field("status", status);
    if (record) {
        writer.key("record");
        writer.record(*record);
    } else {
        writer.null("record");
    }
    writer.close();
    return writer.take();
}

std::optional<AlignRecord> parseRecord(std::string_view text) {
    const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
    if (!json.is_object()) return std::nullopt;
    try {
        AlignRecord r;
        json.at("songId").get_to(r.songId);
        json.at("matchKey").get_to(r.matchKey);
        json.at("sourceHash").get_to(r.sourceHash);
        const auto status = parseStatus(json.at("status").get<std::string>());
        if (!status) return std::nullopt;
        r.status = *status;
        if (auto it = json.find("lyrics"); it != json.end() && !it->is_null()) r.lyrics = it->get<Lyrics>();
        if (auto it = json.find("language"); it != json.end() && !it->is_null()) r.language = it->get<std::string>();
        if (auto it = json.find("meanScore"); it != json.end() && !it->is_null()) {
            r.meanScore = static_cast<float>(it->get<double>());
        }
        json.at("version").get_to(r.version);
        if (auto it = json.find("alignVersion"); it != json.end()) it->get_to(r.alignVersion);
        return r;
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

std::string javaFloat(float value) {
    if (std::isnan(value)) return "NaN";
    if (std::isinf(value)) return value > 0 ? "Infinity" : "-Infinity";
    if (value == 0.0f) return std::signbit(value) ? "-0.0" : "0.0";

    // Shortest round-trip digits in scientific form, e.g. "2.3438352e-01".
    char buffer[32];
    const auto [end, error] = std::to_chars(buffer, buffer + sizeof buffer, value, std::chars_format::scientific);
    if (error != std::errc{}) return "0.0";
    std::string_view sci(buffer, end);

    std::string sign;
    if (sci.front() == '-') {
        sign = "-";
        sci.remove_prefix(1);
    }
    const auto e = sci.find('e');
    std::string digits;
    for (const char c : sci.substr(0, e)) {
        if (c != '.') digits += c;
    }
    int exponent = 0;
    const std::string_view exponentText = sci.substr(e + 1);
    std::from_chars(exponentText.data() + (exponentText.front() == '+' ? 1 : 0),
                    exponentText.data() + exponentText.size(), exponent);

    // the old runtime writes plain decimals for 10^-3 <= |value| < 10^7 and "d.dddE<n>" otherwise, always with at least
    // one digit after the point.
    const float magnitude = std::fabs(value);
    if (magnitude >= 1e-3f && magnitude < 1e7f) {
        const int point = exponent + 1;  // digits before the decimal point
        const int count = static_cast<int>(digits.size());
        if (point <= 0) return sign + "0." + std::string(static_cast<std::size_t>(-point), '0') + digits;
        if (point >= count) return sign + digits + std::string(static_cast<std::size_t>(point - count), '0') + ".0";
        return sign + digits.substr(0, static_cast<std::size_t>(point)) + "." +
               digits.substr(static_cast<std::size_t>(point));
    }
    const std::string fraction = digits.size() > 1 ? digits.substr(1) : "0";
    return sign + digits.substr(0, 1) + "." + fraction + "E" + std::to_string(exponent);
}

}  // namespace apollo::aligner
