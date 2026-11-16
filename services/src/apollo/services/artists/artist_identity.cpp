// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/artists/artist_identity.hpp"

#include <fstream>
#include <iterator>
#include <system_error>
#include <unordered_set>
#include <utility>

#include "apollo/error.hpp"
#include "apollo/services/exec/cancel.hpp"

namespace apollo::services {

ArtistIdentity::ArtistIdentity(SubsonicApi& api, std::filesystem::path cacheFile, std::chrono::milliseconds spacing,
                               std::string searchUrl)
    : api_(api), cacheFile_(std::move(cacheFile)), spacing_(spacing), searchUrl_(std::move(searchUrl)) {}

ArtistAliases ArtistIdentity::aliases() const {
    std::scoped_lock lock(mutex_);
    return aliases_;
}

void ArtistIdentity::setOnChanged(OnChanged onChanged) {
    std::scoped_lock lock(mutex_);
    onChanged_ = std::move(onChanged);
}

void ArtistIdentity::publish(ArtistAliases aliases) {
    OnChanged callback;
    {
        std::scoped_lock lock(mutex_);
        aliases_ = std::move(aliases);
        callback = onChanged_;
    }
    if (callback) callback(this->aliases());
}

ArtistCache ArtistIdentity::readCache() const {
    std::ifstream in(cacheFile_, std::ios::binary);
    if (!in) return {};
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return artistCacheFromJson(text).value_or(ArtistCache{});
}

void ArtistIdentity::writeCache(const ArtistCache& cache) const {
    std::error_code error;
    std::filesystem::create_directories(cacheFile_.parent_path(), error);
    auto tmp = cacheFile_;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << artistCacheToJson(cache);
        if (!out.flush()) throw ApiError{"Couldn't write " + tmp.string()};
    }
    std::filesystem::rename(tmp, cacheFile_, error);
    if (error) throw ApiError{"Couldn't write " + cacheFile_.string()};
}

std::optional<std::vector<Candidate>> ArtistIdentity::lookup(const std::string& name) {
    try {
        HttpReply reply = http_.get(searchUrl_,
                                    {{"query", "artist:\"" + name + "\" OR alias:\"" + name + "\""},
                                     {"fmt", "json"},
                                     {"limit", "5"}},
                                    {{"User-Agent", "Apollo/1.0 ( https://github.com/caedvx )"}});
        if (reply.status < 200 || reply.status >= 300) return std::nullopt;
        return artist_grouping::parseMusicBrainzSearch(reply.body);
    } catch (const ApiError&) {
        throwIfStopped();
        return std::nullopt;
    }
}

void ArtistIdentity::refresh() {
    std::vector<Artist> artists;
    try {
        artists = api_.getArtists();
    } catch (const ApiError&) {
        return;
    }
    ArtistCache cache = readCache();
    publish(artist_grouping::group(artists, candidatesByName(cache)));

    std::unordered_set<std::string> cached;
    for (const auto& [name, candidates] : cache) cached.insert(name);
    std::vector<std::string> missing;
    for (const auto& a : artists) {
        // insert() also drops a second library artist with the same name, so each name is asked once.
        if (!a.musicBrainzId && cached.insert(a.name).second) missing.push_back(a.name);
    }
    for (std::size_t i = 0; i < missing.size(); ++i) {
        if (i > 0) cancellableSleep(spacing_);
        auto found = lookup(missing[i]);
        if (!found) continue;
        cache.emplace_back(missing[i], std::move(*found));
        writeCache(cache);
    }
    if (!missing.empty()) publish(artist_grouping::group(artists, candidatesByName(cache)));
}

}  // namespace apollo::services
