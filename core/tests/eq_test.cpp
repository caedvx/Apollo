// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "apollo/eq/biquad.hpp"
#include "apollo/eq/eq_profile.hpp"

using apollo::EqChannel;
using apollo::EqFilter;
using apollo::EqProfile;
using apollo::FilterType;
using Catch::Matchers::WithinAbs;

namespace {

EqChannel channel(std::vector<EqFilter> filters, double preamp = 0.0) {
    return EqChannel{preamp, std::move(filters)};
}

const std::string sample =
    "Preamp: -6.4 dB\n"
    "Filter 1: ON LSC Fc 105 Hz Gain 5.5 dB Q 0.7\n"
    "Filter 2: OFF PK Fc 200 Hz Gain -2 dB Q 1\n"
    "Filter 3: ON PK Fc 2500 Hz Gain -3.1 dB Q 2.2\n"
    "Filter 4: ON HSC Fc 10000 Hz Gain 2 dB Q 0.7";

std::string filters(int n) {
    std::string out;
    for (int i = 1; i <= n; ++i) {
        if (i > 1) out += "\n";
        out += "Filter " + std::to_string(i) + ": ON PK Fc " + std::to_string(20 + i * 100) +
               " Hz Gain 1 dB Q 1";
    }
    return out;
}

std::vector<FilterType> types(const EqChannel& c) {
    std::vector<FilterType> out;
    for (const auto& f : c.filters) out.push_back(f.type);
    return out;
}

bool sameFilter(const EqFilter& a, const EqFilter& b) {
    return a.type == b.type && a.fc == b.fc && a.gainDb == b.gainDb && a.q == b.q &&
           a.enabled == b.enabled;
}

bool sameChannel(const EqChannel& a, const EqChannel& b) {
    return a.preampDb == b.preampDb && std::ranges::equal(a.filters, b.filters, sameFilter);
}

}  // namespace

TEST_CASE("peak_at_fc_matches_gain") {
    const std::vector<double> f{1000.0};
    auto db = apollo::biquad::responseDb(channel({{FilterType::Peak, 1000.0, 6.0, 1.0}}), 48000, f);
    REQUIRE_THAT(db[0], WithinAbs(6.0, 0.01));
}

TEST_CASE("filter_above_nyquist_guard_dropped") {
    EqFilter f{FilterType::Peak, 21000.0, 6.0, 1.0};
    REQUIRE_FALSE(apollo::biquad::coeffs(f, 44100).has_value());
    auto db = apollo::biquad::responseDb(channel({f}), 44100, apollo::biquad::logFreqs());
    REQUIRE(std::ranges::all_of(db, [](double v) { return std::isfinite(v); }));
}

TEST_CASE("preamp_shifts_curve") {
    const std::vector<double> f{100.0, 10000.0};
    auto db = apollo::biquad::responseDb(channel({}, -3.0), 48000, f);
    REQUIRE(std::ranges::all_of(db, [](double v) { return std::abs(v + 3.0) < 1e-9; }));
}

TEST_CASE("auto_preamp_peak_at_or_below_zero") {
    auto c = channel({{FilterType::Peak, 3000.0, 8.0, 2.0}, {FilterType::LowShelf, 100.0, 4.0, 0.7}});
    double pre = apollo::biquad::autoPreampDb(c, 48000);
    c.preampDb = pre;
    auto db = apollo::biquad::responseDb(c, 48000, apollo::biquad::logFreqs());
    double max = *std::ranges::max_element(db);
    INFO("max " << max);
    REQUIRE(max <= 0.0001);
    REQUIRE(max > -0.5);
}

TEST_CASE("log_freqs_span_audible_range") {
    auto f = apollo::biquad::logFreqs(512);
    REQUIRE(f.size() == 512);
    REQUIRE(std::abs(f.front() - 20.0) < 1e-9);
    REQUIRE(std::abs(f.back() - 20000.0) < 1e-6);
}

TEST_CASE("parses_auto_eq_text") {
    auto p = EqProfile::parse("\xEF\xBB\xBF" + sample, "HD600");
    REQUIRE(p.has_value());
    REQUIRE(p->name == "HD600");
    REQUIRE(p->left.preampDb == -6.4);
    REQUIRE(types(p->left) ==
            std::vector{FilterType::LowShelf, FilterType::Peak, FilterType::HighShelf});
    REQUIRE_FALSE(p->right.has_value());
}

TEST_CASE("parses_crlf_and_bom") {
    auto p = EqProfile::parse(
        "\xEF\xBB\xBFPreamp: -6.2 dB\r\nFilter 1: ON PK Fc 100 Hz Gain 3 dB Q 1.41\r\n", "x");
    REQUIRE(p.has_value());
    REQUIRE(p->left.preampDb == -6.2);
    REQUIRE(p->left.filters.size() == 1);
    REQUIRE(p->left.filters[0].type == FilterType::Peak);
    REQUIRE(p->left.filters[0].fc == 100.0);
    REQUIRE(p->left.filters[0].gainDb == 3.0);
    REQUIRE(p->left.filters[0].q == 1.41);
}

TEST_CASE("shelf_aliases_parse") {
    auto p = EqProfile::parse(
        "Filter 1: ON LS Fc 100 Hz Gain 1 dB Q 0.7\nFilter 2: ON HSQ Fc 9000 Hz Gain 1 dB Q 0.7\n"
        "Filter 3: ON LSQ Fc 90 Hz Gain 1 dB Q 0.7\nFilter 4: ON HS Fc 8000 Hz Gain 1 dB Q 0.7",
        "x");
    REQUIRE(p.has_value());
    REQUIRE(types(p->left) == std::vector{FilterType::LowShelf, FilterType::HighShelf,
                                          FilterType::LowShelf, FilterType::HighShelf});
}

TEST_CASE("parses_per_ear_different_counts") {
    std::string text = "Channel: L\nPreamp: -5 dB\n";
    for (int i = 0; i < 10; ++i)
        text += "Filter " + std::to_string(i + 1) + ": ON PK Fc " + std::to_string(100 * (i + 1)) +
                " Hz Gain 1 dB Q 1\n";
    text += "Channel: R\nPreamp: -4 dB\n";
    for (int i = 0; i < 7; ++i)
        text += "Filter " + std::to_string(i + 1) + ": ON PK Fc " + std::to_string(150 * (i + 1)) +
                " Hz Gain -1 dB Q 1\n";
    auto p = EqProfile::parse(text, "x");
    REQUIRE(p.has_value());
    REQUIRE(p->perEar());
    REQUIRE(p->left.filters.size() == 10);
    REQUIRE(p->right->filters.size() == 7);
    REQUIRE(p->left.preampDb == -5.0);
    REQUIRE(p->right->preampDb == -4.0);
}

TEST_CASE("accepts_32_filters") {
    auto p = EqProfile::parse(filters(32), "x");
    REQUIRE(p.has_value());
    REQUIRE(p->left.filters.size() == 32);
}

TEST_CASE("rejects_33_filters") {
    REQUIRE_FALSE(EqProfile::parse(filters(33), "x").has_value());
}

TEST_CASE("rejects_graphic_eq_and_unreadable_preamp") {
    REQUIRE_FALSE(EqProfile::parse("GraphicEQ: 20 -1; 30 -2", "x").has_value());
    REQUIRE_FALSE(
        EqProfile::parse("Preamp: loud\nFilter 1: ON PK Fc 100 Hz Gain 1 dB Q 1", "x").has_value());
}

TEST_CASE("to_text_round_trips") {
    auto p = EqProfile::parse(sample, "x");
    REQUIRE(p.has_value());
    auto again = EqProfile::parse(p->toText(), "x");
    REQUIRE(again.has_value());
    REQUIRE(sameChannel(p->left, again->left));

    auto ear = EqProfile::parse(
        "Channel: L\nFilter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\nChannel: R\nFilter 1: ON PK Fc 200 Hz "
        "Gain 2 dB Q 1",
        "x");
    REQUIRE(ear.has_value());
    auto ear2 = EqProfile::parse(ear->toText(), "y");
    REQUIRE(ear2.has_value());
    REQUIRE(sameChannel(ear->left, ear2->left));
    REQUIRE(ear2->right.has_value());
    REQUIRE(sameChannel(*ear->right, *ear2->right));
}

TEST_CASE("tiny_values_write_without_scientific_notation") {
    EqProfile p{"i", "n", EqChannel{-0.00001, {{FilterType::Peak, 1000.0, 0.000005, 1.0}}},
                std::nullopt};
    auto text = p.toText();
    INFO(text);
    REQUIRE(text.find('E') == std::string::npos);
    REQUIRE(text.starts_with("Preamp: -0.00001 dB"));
}

TEST_CASE("new_id_is_uuid_v4") {
    auto id = EqProfile::newId();
    REQUIRE(id.size() == 36);
    for (std::size_t i = 0; i < id.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            REQUIRE(id[i] == '-');
        } else {
            REQUIRE(((id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f')));
        }
    }
    REQUIRE(id[14] == '4');
    REQUIRE(std::string("89ab").find(id[19]) != std::string::npos);
    REQUIRE(EqProfile::newId() != id);
}

TEST_CASE("extreme_numbers_never_throw") {
    const std::string huge(400, '9');
    const std::string tiny = "0." + std::string(400, '0') + "1";
    REQUIRE_FALSE(
        EqProfile::parse("Preamp: " + huge + " dB\nFilter 1: ON PK Fc 100 Hz Gain 1 dB Q 1", "x")
            .has_value());
    REQUIRE_FALSE(
        EqProfile::parse("Filter 1: ON PK Fc " + huge + " Hz Gain 1 dB Q 1", "x").has_value());
    REQUIRE_FALSE(
        EqProfile::parse("Filter 1: ON PK Fc 100 Hz Gain 1 dB Q " + tiny, "x").has_value());
    auto p = EqProfile::parse("Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\n"
                              "Filter 2: ON PK Fc 100 Hz Gain 1 dB Q " + tiny, "x");
    REQUIRE(p.has_value());
    REQUIRE(p->left.filters.size() == 1);
}

TEST_CASE("to_text_huge_and_half_even") {
    EqProfile p{"i", "n", EqChannel{0.0, {{FilterType::Peak, 1e300, 0.0000005, 1.0}}}, std::nullopt};
    REQUIRE_NOTHROW(p.toText());
    REQUIRE(p.toText().find("Gain 0 dB") != std::string::npos);
}
