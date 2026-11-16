// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo {

/// Decaying skip and play scores for one song, as of updatedMs. banned mirrors a 1-star rating.
struct TasteEntry {
    double skip = 0;
    double play = 0;
    std::int64_t updatedMs = 0;
    std::optional<std::string> artistId;
    bool banned = false;
};

/// Immutable value: every change returns a new state.
class TasteState {
public:
    using Entries = std::unordered_map<std::string, TasteEntry>;

    TasteState() = default;
    explicit TasteState(Entries entries) : entries_(std::move(entries)) {}

    const Entries& entries() const { return entries_; }

    std::optional<TasteEntry> decayed(const std::string& id, std::int64_t nowMs) const;

    TasteState skipped(const std::string& id, std::int64_t nowMs, std::optional<std::string> artistId = {}) const;
    TasteState played(const std::string& id, std::int64_t nowMs, std::optional<std::string> artistId = {}) const;
    TasteState banned(const std::string& id, std::int64_t nowMs, bool on, std::optional<std::string> artistId = {}) const;
    TasteState reset(const std::string& id) const;

    std::unordered_set<std::string> buried(std::int64_t nowMs) const;
    std::unordered_set<std::string> bannedIds() const;
    TasteState compacted(std::int64_t nowMs) const;

    static constexpr double FADED = 0.05;

private:
    Entries entries_;
};

namespace taste_rules {

inline constexpr std::int64_t HALF_LIFE_MS = 14 * 86'400'000LL;
inline constexpr double BURY_AT = 1.5;
inline constexpr int ARTIST_PENALTY_FROM = 3;

double decay(std::int64_t elapsedMs);

/// Drops banned and buried songs, moves heavily skipped artists last (order kept otherwise), then tops up with the
/// least-skipped buried songs when fewer than half of count survive.
std::vector<Song> rank(const std::vector<Song>& candidates, const TasteState& state, std::int64_t nowMs, int count);

/// Starred or recently played-through songs; mixes give them extra weight rather than fixed slots.
std::unordered_set<std::string> boosted(const std::vector<Song>& candidates, const TasteState& state, std::int64_t nowMs);

}  // namespace taste_rules
}  // namespace apollo
