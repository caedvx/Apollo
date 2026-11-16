// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/artists/artist_aliases_json.hpp"
#include "apollo/artists/artist_grouping.hpp"
#include "apollo/services/net/http.hpp"

namespace apollo::services {

/// Works out which library artists are the same person (Ye / Kanye West) through MusicBrainz.
/// Each name is looked up once, at most one request per `spacing`, and remembered in `cacheFile` (artists.json).
class ArtistIdentity {
public:
    /// Called on the thread running refresh() whenever the aliases change; hop to the UI thread yourself.
    using OnChanged = std::function<void(const ArtistAliases&)>;

    ArtistIdentity(SubsonicApi& api, std::filesystem::path cacheFile,
                   std::chrono::milliseconds spacing = std::chrono::milliseconds{1'100},
                   std::string searchUrl = "https://musicbrainz.org/ws/2/artist/");

    /// The current grouping; safe from any thread.
    ArtistAliases aliases() const;
    void setOnChanged(OnChanged onChanged);

    /// Blocking: groups from the cache at once, then looks up uncached names and regroups. Call on a worker.
    /// A library that can't be listed leaves everything as it was; a failed lookup is retried next time.
    void refresh();

private:
    ArtistCache readCache() const;
    void writeCache(const ArtistCache& cache) const;
    std::optional<std::vector<Candidate>> lookup(const std::string& name);
    void publish(ArtistAliases aliases);

    SubsonicApi& api_;
    HttpClient http_;
    std::filesystem::path cacheFile_;
    std::chrono::milliseconds spacing_;
    std::string searchUrl_;
    mutable std::mutex mutex_;
    ArtistAliases aliases_;
    OnChanged onChanged_;
};

}  // namespace apollo::services
