// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/lyrics/lyrics.hpp"
#include "apollo/model/models.hpp"

namespace apollo {

struct HttpResponse {
    int status;
    std::string body;
};

/// nullopt or ApiError both mean the server could not be reached; nothing else may escape.
class LyricsHttp {
public:
    virtual ~LyricsHttp() = default;
    virtual std::optional<HttpResponse> get(const std::string& url,
                                            const std::vector<std::pair<std::string, std::string>>& query,
                                            const std::vector<std::pair<std::string, std::string>>& headers) = 0;
};

/// Where found lyrics, and songs known to have none, are kept. Implementations translate every failure into
/// ApiError; nothing else may escape.
class LyricsStore {
public:
    /** `final`: synced, or the online catalogue has already been asked, so don't look again. */
    struct Found {
        Lyrics lyrics;
        bool final = true;
    };
    struct NotFound {};
    using Entry = std::variant<Found, NotFound>;

    virtual ~LyricsStore() = default;
    virtual std::optional<Entry> get(const std::string& songId) = 0;
    virtual void put(const Song& song, const Entry& entry) = 0;
};

void realSleep(std::chrono::milliseconds duration);

/**
 * Lyrics for a song, preferring synced ones: the server's (embedded or .lrc), then LRCLIB by exact
 * match, then LRCLIB search matched on title and length. Results are remembered in the store; a busy or
 * unreachable LRCLIB is asked again next time rather than recorded as a miss.
 */
class LyricsFinder {
public:
    LyricsFinder(SubsonicApi& api, LyricsHttp& http, LyricsStore& store,
                 std::function<void(std::chrono::milliseconds)> sleep = realSleep,
                 std::chrono::milliseconds retryDelay = std::chrono::milliseconds(1500));

    std::optional<Lyrics> cached(const std::string& songId);
    std::optional<Lyrics> lyrics(const Song& song);

    /** "Here Comes The Sun (Remastered 2009)" -> "Here Comes The Sun". */
    static std::string cleanTitle(std::string_view title);
    /** "Kanye West; Lil Wayne" or "The Weeknd featuring Kendrick" -> the first artist; "Simon & Garfunkel" stays whole. */
    static std::string mainArtist(const std::optional<std::string>& artist);
    /** Lowercased letters and digits only, for comparing titles. */
    static std::string key(std::string_view text);

private:
    struct Online {
        enum class Kind { Hit, Missing, Unavailable };
        Kind kind;
        Lyrics lyrics{};
    };
    using Params = std::vector<std::pair<std::string, std::string>>;

    Online lrclib(const Song& song);
    std::optional<HttpResponse> request(const std::string& path, const Params& query);

    SubsonicApi& api_;
    LyricsHttp& http_;
    LyricsStore& store_;
    std::function<void(std::chrono::milliseconds)> sleep_;
    std::chrono::milliseconds retryDelay_;
};

}  // namespace apollo
