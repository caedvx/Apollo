// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/mix/continuous_play.hpp"

#include <algorithm>
#include <unordered_set>
#include <utility>

#include "apollo/error.hpp"

namespace apollo {

ContinuousPlay::ContinuousPlay(MixEngine& engine, SubsonicApi& api, std::function<ContinuousSettings()> settings)
    : engine_(engine), api_(api), settings_(std::move(settings)) {}

int ContinuousPlay::topUp(QueueControl& queue, const Song& current) {
    const ContinuousSettings s = settings_();
    if (!s.enabled) return 0;
    std::unique_lock running{running_, std::try_to_lock};
    if (!running.owns_lock()) return 0;

    const int firstToKeep = std::max(queue.currentIndex() - s.keepPlayed, 0);
    if (firstToKeep > 0) queue.removeRange(0, firstToKeep);

    const auto mix = engine_.continuousMix(current.id, current.artistId, TOP_UP_COUNT);
    const auto fresh = newSongs(mix, queue);
    if (!fresh.empty()) {
        queue.enqueue(fresh);
        return static_cast<int>(fresh.size());
    }
    if (!s.randomFallback) return 0;

    std::vector<Song> random;
    try {
        random = api_.getRandomSongs(TOP_UP_COUNT);
    } catch (const ApiError&) {
    }
    const auto freshRandom = newSongs(engine_.ranked(random, TOP_UP_COUNT), queue);
    if (!freshRandom.empty()) queue.enqueue(freshRandom);
    return static_cast<int>(freshRandom.size());
}

std::vector<Song> ContinuousPlay::newSongs(const std::vector<Song>& candidates, QueueControl& queue) {
    const auto ids = queue.queueIds();
    std::unordered_set<std::string> seen{ids.begin(), ids.end()};
    std::vector<Song> out;
    for (const auto& song : candidates)
        if (seen.insert(song.id).second) out.push_back(song);
    return out;
}

}  // namespace apollo
