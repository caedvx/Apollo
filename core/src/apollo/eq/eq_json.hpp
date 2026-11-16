// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "apollo/eq/eq_profile.hpp"

namespace apollo {

/// An EQ profile as the old app stores it in eq/<id>.json: filter types by enum name (PEAK, LOW_SHELF,
/// HIGH_SHELF), not AutoEq codes.
std::string profileToJson(const EqProfile& profile);
/// nullopt for anything that isn't a readable profile.
std::optional<EqProfile> profileFromJson(std::string_view text);

}  // namespace apollo
