// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace apollo {

enum class FilterType { Peak, LowShelf, HighShelf };

std::string_view code(FilterType type);

struct EqFilter {
    FilterType type;
    double fc;
    double gainDb;
    double q;
    bool enabled = true;
};

struct EqChannel {
    double preampDb;
    std::vector<EqFilter> filters;
};

struct EqProfile {
    static constexpr int MAX_FILTERS = 32;
    static constexpr double MAX_GAIN_DB = 30.0;
    static constexpr double MIN_FC_HZ = 10.0;
    static constexpr double MAX_SHELF_Q = 10.0;

    std::string id;
    std::string name;
    EqChannel left;
    std::optional<EqChannel> right;

    bool perEar() const { return right.has_value(); }
    std::string toText() const;
    static std::optional<EqProfile> parse(std::string_view text, std::string name);
    static std::string newId();
};

}  // namespace apollo
