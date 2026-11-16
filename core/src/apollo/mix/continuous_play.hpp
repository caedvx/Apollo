// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/mix/mix_engine.hpp"

namespace apollo {

class QueueControl {
public:
    virtual ~QueueControl() = default;
    virtual int currentIndex() = 0;
    virtual std::vector<std::string> queueIds() = 0;
    virtual void removeRange(int from, int toExclusive) = 0;
    virtual void enqueue(const std::vector<Song>& songs) = 0;
};

struct ContinuousSettings {
    bool enabled;
    bool randomFallback;
    int keepPlayed;
};

class ContinuousPlay {
public:
    static constexpr int TOP_UP_COUNT = 25;

    ContinuousPlay(MixEngine& engine, SubsonicApi& api, std::function<ContinuousSettings()> settings);

    /// Returns how many songs were added; 0 when disabled, already running or nothing new.
    int topUp(QueueControl& queue, const Song& current);

private:
    static std::vector<Song> newSongs(const std::vector<Song>& candidates, QueueControl& queue);

    MixEngine& engine_;
    SubsonicApi& api_;
    std::function<ContinuousSettings()> settings_;
    std::mutex running_;
};

}  // namespace apollo
