// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "apollo/eq/eq_profile.hpp"

namespace apollo::services {

struct FilterCommand {
    std::string target;
    std::string name;
    std::string value;
    bool operator==(const FilterCommand&) const = default;
};

/// mpv lavfi graph for a profile: stereo split, per ear a preamp then a fixed chain of SLOTS biquads, joined back.
/// The fixed shape means edits are live parameter commands and never a graph rebuild.
namespace eq_lavfi {

inline constexpr const char* LABEL = "eq";
inline constexpr int SLOTS = EqProfile::MAX_FILTERS;

bool isActive(const std::optional<EqProfile>& profile);
/// nullopt when there is nothing to apply (no profile, or every filter off and no preamp).
std::optional<std::string> build(const std::optional<EqProfile>& profile, int sampleRate, bool autoPreamp);
std::vector<FilterCommand> commands(const EqProfile& profile, int sampleRate, bool autoPreamp);
/// A double the way the old app prints it: "1.0", "-4.0", "0.123", "1.0E-5".
std::string formatDouble(double value);

}  // namespace eq_lavfi
}  // namespace apollo::services
