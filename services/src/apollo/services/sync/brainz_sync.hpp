// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/model/models.hpp"
#include "apollo/services/config/config.hpp"

namespace apollo::services {

/// Ratings to MusicBrainz and favourite songs to ListenBrainz loves. An empty hook means that service is off.
/// Anything without a MusicBrainz ID in its tags can't be matched, so it's skipped. Blocking: call on a worker.
class BrainzSync {
public:
    using RateHook = std::function<void(const std::string& id, int stars)>;
    using LoveHook = std::function<void(const std::string& recordingId, bool on)>;
    using Progress = std::function<void(const std::string& line)>;

    BrainzSync(RateHook rateRelease, RateHook rateRecording, LoveHook love);

    void albumRated(const Album& album, int rating);
    void songRated(const Song& song, int rating);
    void songStarred(const Song& song, bool on);

    /// Pushes what Navidrome already holds: every rated album, and every favourite song as a love.
    /// (Navidrome can't list rated songs, so song ratings sync as they're set.) Returns a summary line.
    std::string syncAll(SubsonicApi& api, const Progress& progress);

private:
    RateHook rateRelease_;
    RateHook rateRecording_;
    LoveHook love_;
};

/// The sync the settings ask for: MusicBrainz when it's on with a user and password, ListenBrainz when it's on with
/// a token. nullptr when neither applies. Base URLs are for tests.
std::unique_ptr<BrainzSync> makeBrainzSync(const Config& config, const std::optional<std::string>& musicBrainzPassword,
                                           const std::optional<std::string>& listenBrainzToken,
                                           const std::string& musicBrainzUrl = "https://musicbrainz.org/ws/2",
                                           const std::string& listenBrainzUrl = "https://api.listenbrainz.org/1");

}  // namespace apollo::services
