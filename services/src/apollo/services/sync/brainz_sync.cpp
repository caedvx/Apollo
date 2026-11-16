// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/sync/brainz_sync.hpp"

#include <chrono>
#include <utility>
#include <vector>

#include "apollo/services/sync/brainz.hpp"

namespace apollo::services {
namespace {

constexpr std::size_t PAGE = 500;

std::string count(int n, const std::string& one, const std::string& many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

}  // namespace

BrainzSync::BrainzSync(RateHook rateRelease, RateHook rateRecording, LoveHook love)
    : rateRelease_(std::move(rateRelease)), rateRecording_(std::move(rateRecording)), love_(std::move(love)) {}

void BrainzSync::albumRated(const Album& album, int rating) {
    if (album.musicBrainzId && rateRelease_) rateRelease_(*album.musicBrainzId, rating);
}

void BrainzSync::songRated(const Song& song, int rating) {
    if (song.musicBrainzId && rateRecording_) rateRecording_(*song.musicBrainzId, rating);
}

void BrainzSync::songStarred(const Song& song, bool on) {
    if (song.musicBrainzId && love_) love_(*song.musicBrainzId, on);
}

std::string BrainzSync::syncAll(SubsonicApi& api, const Progress& progress) {
    int rated = 0;
    int loved = 0;
    int unmatched = 0;
    if (rateRelease_) {
        int offset = 0;
        while (true) {
            std::vector<Album> page = api.getAlbumList2("highest", static_cast<int>(PAGE), offset);
            std::size_t ratedHere = 0;
            for (const auto& album : page) {
                if (album.userRating.value_or(0) <= 0) continue;
                ++ratedHere;
                if (!album.musicBrainzId) {
                    ++unmatched;
                    continue;
                }
                rateRelease_(*album.musicBrainzId, *album.userRating);
                ++rated;
                progress("Albums: " + std::to_string(rated));
            }
            // Highest-rated comes first, so the first unrated album means the rest are unrated too.
            if (page.size() < PAGE || ratedHere < page.size()) break;
            offset += static_cast<int>(PAGE);
        }
    }
    if (love_) {
        for (const auto& song : api.getStarred().songs) {
            if (!song.musicBrainzId) {
                ++unmatched;
                continue;
            }
            love_(*song.musicBrainzId, true);
            ++loved;
            progress("Loves: " + std::to_string(loved));
        }
    }
    std::string summary = "Synced " + count(rated, "album rating", "album ratings") + " and " +
                          count(loved, "loved song", "loved songs") + ".";
    if (unmatched > 0) summary += " " + std::to_string(unmatched) + " had no MusicBrainz ID.";
    return summary;
}

std::unique_ptr<BrainzSync> makeBrainzSync(const Config& config, const std::optional<std::string>& musicBrainzPassword,
                                           const std::optional<std::string>& listenBrainzToken,
                                           const std::string& musicBrainzUrl, const std::string& listenBrainzUrl) {
    std::shared_ptr<MusicBrainz> mb;
    if (musicBrainzPassword && config.musicBrainzOn && !config.musicBrainzUser.empty()) {
        mb = std::make_shared<MusicBrainz>(config.musicBrainzUser, *musicBrainzPassword, std::chrono::milliseconds{1'100},
                                           musicBrainzUrl);
    }
    std::shared_ptr<ListenBrainz> lb;
    if (listenBrainzToken && config.listenBrainzOn) lb = std::make_shared<ListenBrainz>(*listenBrainzToken, listenBrainzUrl);
    if (!mb && !lb) return nullptr;

    BrainzSync::RateHook rateRelease, rateRecording;
    BrainzSync::LoveHook love;
    if (mb) {
        rateRelease = [mb](const std::string& id, int stars) { mb->rateRelease(id, stars); };
        rateRecording = [mb](const std::string& id, int stars) { mb->rateRecording(id, stars); };
    }
    if (lb) love = [lb](const std::string& id, bool on) { lb->love(id, on); };
    return std::make_unique<BrainzSync>(std::move(rateRelease), std::move(rateRecording), std::move(love));
}

}  // namespace apollo::services
