// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/taste/taste_json.hpp"
#include "apollo/taste/taste_state.hpp"

namespace apollo {

inline constexpr std::string_view BURIED_PLAYLIST = "Auto DJ: buried";

/// Implementations translate every failure into ApiError; nothing else may escape.
class TasteCache {
public:
    virtual ~TasteCache() = default;
    virtual std::optional<TasteSnapshot> load() = 0;
    virtual void save(const TasteSnapshot& snapshot) = 0;
};

class NoTasteCache : public TasteCache {
public:
    std::optional<TasteSnapshot> load() override { return std::nullopt; }
    void save(const TasteSnapshot&) override {}
};

using Clock = std::function<std::int64_t()>;
std::int64_t currentTimeMs();

/**
 * Keeps taste in step with Navidrome: the "Auto DJ: buried" playlist holds buried and banned songs, its comment
 * the scores. A song taken out of the playlist anywhere is forgotten on the next pull. record() only updates local
 * state; the caller calls flush() a few seconds after the last record() to push.
 */
class TasteSync {
public:
    static constexpr std::int64_t PULL_EVERY_MS = 5 * 60'000;

    TasteSync(SubsonicApi& api, TasteCache& cache, Clock clock = currentTimeMs);

    TasteState state();
    void record(const std::function<TasteState(const TasteState&)>& change);
    void flush();

private:
    void pull();
    void push();
    void save();

    SubsonicApi& api_;
    TasteCache& cache_;
    Clock clock_;
    std::mutex mutex_;
    TasteState current_;
    std::optional<std::set<std::string>> members_;
    std::int64_t membersAt_ = 0;
    /// Playlist songs whose scores this device doesn't have (another device's, or an unreadable comment).
    std::set<std::string> foreign_;
    std::optional<std::string> playlistId_;
    std::int64_t pulledAt_ = INT64_MIN / 2;
    bool dirty_ = false;
};

}  // namespace apollo
