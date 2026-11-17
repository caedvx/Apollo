// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo::services {

/// What the audio path is doing, for the Bit-perfect badge: the file's format and rate, what the device runs at.
struct AudioPath {
    std::optional<std::string> fileFormat;
    std::optional<int> fileRate;
    std::optional<int> fileBits;
    std::optional<int> deviceRate;
    std::optional<std::string> deviceFormat;
    bool eqOn = false;
    bool operator==(const AudioPath&) const = default;
};

struct PlayerState {
    std::vector<Song> queue;
    int index = -1;
    bool playing = false;
    std::int64_t positionMs = 0;
    std::int64_t durationMs = 0;
    std::optional<std::string> mixSeed;
    std::optional<AudioPath> path;
    std::optional<std::string> error;
    int volume = 100;

    /// Points into this state's queue, so it can't be called on a temporary: `player.state().current()` would
    /// dangle at the end of the statement. Keep the state in a variable first.
    const Song* current() const& {
        return index >= 0 && index < static_cast<int>(queue.size()) ? &queue[static_cast<std::size_t>(index)] : nullptr;
    }
    const Song* current() const&& = delete;
    bool operator==(const PlayerState&) const = default;
};

}  // namespace apollo::services
