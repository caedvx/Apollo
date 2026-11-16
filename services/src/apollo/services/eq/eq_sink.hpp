// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>

#include "apollo/eq/eq_profile.hpp"

namespace apollo::services {

/// Where EqController sends the active profile; the player implements it. nullopt removes the EQ for a bit-exact path.
class EqSink {
public:
    virtual ~EqSink() = default;
    virtual void setEq(const std::optional<EqProfile>& profile, bool autoPreamp) = 0;
};

}  // namespace apollo::services
