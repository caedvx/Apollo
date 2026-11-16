// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/taste/taste.hpp"

namespace apollo {

/// Implementations translate every failure into ApiError; nothing else may escape.
class MixHooks {
public:
    virtual ~MixHooks() = default;
    virtual void save(SeedType, const std::string& /*seedId*/, const std::vector<Song>&) {}
    virtual std::vector<Song> fallback(SeedType, const std::string& /*seedId*/, int /*count*/) { return {}; }
    virtual bool isOffline() { return false; }
};

MixHooks& noHooks();

/// Safe to share between threads: the random generator is guarded by a mutex.
class MixEngine {
public:
    /// Candidates fetched per mix slot, so repeat mixes from one seed can differ.
    static constexpr int POOL = 3;
    static constexpr double BOOST = 2.0;

    MixEngine(SubsonicApi& api, MixHooks& hooks = noHooks(), Taste& taste = noTaste(),
              std::uint64_t seed = std::random_device{}());

    /// Songs not emitted before, at most count in total. onBatch gets each non-empty batch as it is ready.
    std::vector<Song> instantMix(const std::string& seedId, SeedType type, int count,
                                 const std::function<void(const std::vector<Song>&)>& onBatch = {});

    std::vector<Song> continuousMix(const std::string& trackId, const std::optional<std::string>& artistId, int count);

    /// Candidates in taste order, banned and buried ones left out; also used for random top-ups. Sonic-similarity
    /// servers answer the same seed with the same list, so candidates are first shuffled, closer and boosted ones
    /// kept likelier.
    std::vector<Song> ranked(const std::vector<Song>& candidates, int count);

private:
    std::vector<Song> continuousCandidates(const std::string& trackId, const std::optional<std::string>& artistId,
                                           int count);
    std::vector<Song> shuffled(const std::vector<Song>& candidates, const std::unordered_set<std::string>& boosted);
    std::vector<Song> fetched(SeedType type, const std::string& seedId, const std::vector<Song>& songs);

    SubsonicApi& api_;
    MixHooks& hooks_;
    Taste& taste_;
    std::mutex rngMutex_;
    std::mt19937_64 rng_;
};

}  // namespace apollo
