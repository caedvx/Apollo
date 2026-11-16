// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>

#include "apollo/taste/taste_state.hpp"

namespace apollo {

/// What a device keeps between runs: the scores, and the playlist members it last saw, to spot removals.
struct TasteSnapshot {
    std::unordered_map<std::string, TasteEntry> entries;
    std::set<std::string> members;
    std::int64_t membersAtMs = 0;
};

std::string snapshotToJson(const TasteSnapshot& snapshot);
std::optional<TasteSnapshot> snapshotFromJson(std::string_view text);

/// The scores as stored in the Auto DJ playlist comment.
std::string encodeWire(const TasteState& state);
/// Garbage or a missing comment gives an empty state.
TasteState decodeWire(std::optional<std::string_view> comment);

/// Newer updatedMs per song wins.
TasteState merge(const TasteState& local, const TasteState& remote);

}  // namespace apollo
