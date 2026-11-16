// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/mix/mix_engine.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <utility>

#include "apollo/error.hpp"

namespace apollo {

MixHooks& noHooks() {
    static MixHooks instance;
    return instance;
}

MixEngine::MixEngine(SubsonicApi& api, MixHooks& hooks, Taste& taste, std::uint64_t seed)
    : api_(api), hooks_(hooks), taste_(taste), rng_(seed) {}

std::vector<Song> MixEngine::instantMix(const std::string& seedId, SeedType type, int count,
                                        const std::function<void(const std::vector<Song>&)>& onBatch) {
    std::vector<Song> out;
    std::unordered_set<std::string> seen;

    auto emitNew = [&](const std::vector<Song>& candidates, bool picked = true) {
        std::vector<Song> fresh;
        for (const auto& s : candidates) {
            if (static_cast<int>(seen.size()) >= count) break;
            if (seen.insert(s.id).second) fresh.push_back(s);
        }
        if (fresh.empty()) return;
        if (picked) {
            std::vector<std::string> ids;
            for (const auto& s : fresh) ids.push_back(s.id);
            taste_.picked(ids);
        }
        out.insert(out.end(), fresh.begin(), fresh.end());
        if (onBatch) onBatch(fresh);
    };

    if (hooks_.isOffline()) {
        emitNew(ranked(hooks_.fallback(type, seedId, count * POOL), count));
        return out;
    }
    try {
        switch (type) {
            case SeedType::Track:
                emitNew({api_.getSong(seedId)}, false);
                break;
            case SeedType::Artist:
                emitNew(ranked(fetched(SeedType::Artist, seedId, api_.getSimilarSongs2(seedId, count * POOL)), count));
                break;
            case SeedType::Album: {
                auto songs = api_.getAlbum(seedId).songs;
                if (static_cast<int>(songs.size()) > count) songs.resize(std::max(count, 0));
                emitNew(fetched(SeedType::Album, seedId, songs), false);
                break;
            }
        }
    } catch (const ApiError&) {
        emitNew(ranked(hooks_.fallback(type, seedId, count * POOL), count));
        return out;
    }
    if (static_cast<int>(seen.size()) < count / 2) {
        std::vector<Song> topUp;
        try {
            topUp = fetched(SeedType::Track, seedId, api_.getSimilarSongs(seedId, count * POOL));
        } catch (const ApiError&) {
            topUp = hooks_.fallback(SeedType::Track, seedId, count * POOL);
        }
        emitNew(ranked(topUp, count));
    }
    return out;
}

std::vector<Song> MixEngine::continuousMix(const std::string& trackId, const std::optional<std::string>& artistId,
                                           int count) {
    auto out = ranked(continuousCandidates(trackId, artistId, count * 2), count);
    std::vector<std::string> ids;
    for (const auto& s : out) ids.push_back(s.id);
    taste_.picked(ids);
    return out;
}

std::vector<Song> MixEngine::continuousCandidates(const std::string& trackId,
                                                  const std::optional<std::string>& artistId, int count) {
    const bool byArtist = artistId && !artistId->empty();
    if (hooks_.isOffline()) {
        return byArtist ? hooks_.fallback(SeedType::Artist, *artistId, count)
                        : hooks_.fallback(SeedType::Track, trackId, count);
    }
    try {
        if (byArtist) {
            auto similar = api_.getSimilarSongs2(*artistId, count);
            if (!similar.empty()) return fetched(SeedType::Artist, *artistId, similar);
        }
        return fetched(SeedType::Track, trackId, api_.getSimilarSongs(trackId, count));
    } catch (const ApiError&) {
        return byArtist ? hooks_.fallback(SeedType::Artist, *artistId, count)
                        : hooks_.fallback(SeedType::Track, trackId, count);
    }
}

std::vector<Song> MixEngine::ranked(const std::vector<Song>& candidates, int count) {
    auto out = taste_.rank(shuffled(candidates, taste_.boosted(candidates)), count);
    if (static_cast<int>(out.size()) > count) out.resize(std::max(count, 0));
    return out;
}

// Weighted sampling without replacement (Efraimidis-Spirakis): position i of n weighs n - i, boosted songs double.
std::vector<Song> MixEngine::shuffled(const std::vector<Song>& candidates,
                                      const std::unordered_set<std::string>& boosted) {
    const auto n = candidates.size();
    std::uniform_real_distribution<double> unit{0.0, 1.0};
    std::vector<std::pair<double, std::size_t>> keyed;
    keyed.reserve(n);
    std::scoped_lock lock{rngMutex_};
    for (std::size_t i = 0; i < n; ++i) {
        const double weight = static_cast<double>(n - i) * (boosted.contains(candidates[i].id) ? BOOST : 1.0);
        keyed.emplace_back(-std::log(1.0 - unit(rng_)) / weight, i);
    }
    std::ranges::stable_sort(keyed, {}, &std::pair<double, std::size_t>::first);
    std::vector<Song> out;
    out.reserve(n);
    for (const auto& [key, i] : keyed) out.push_back(candidates[i]);
    return out;
}

std::vector<Song> MixEngine::fetched(SeedType type, const std::string& seedId, const std::vector<Song>& songs) {
    if (!songs.empty()) hooks_.save(type, seedId, songs);
    return songs;
}

}  // namespace apollo
