// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <chrono>
#include <mutex>
#include <optional>
#include <string>

#include "apollo/services/net/http.hpp"

namespace apollo::services {

inline constexpr const char* BRAINZ_USER_AGENT = "ApolloDesktop/1.0 ( https://caedvx.github.io )";

/// Ratings on MusicBrainz, one star = 20 points. Writes use HTTP digest login with the account's own
/// username and password; requests are spaced `spacing` apart to stay inside MusicBrainz's rate limit.
/// Blocking: call on a worker. Failures throw ApiError with a message for the user.
class MusicBrainz {
public:
    MusicBrainz(std::string user, std::string password, std::chrono::milliseconds spacing = std::chrono::milliseconds{1'100},
                std::string baseUrl = "https://musicbrainz.org/ws/2");

    /// Rates the album a release belongs to (its release group), which is what MusicBrainz rates.
    void rateRelease(const std::string& releaseId, int stars);
    void rateRecording(const std::string& recordingId, int stars);

private:
    void submit(const std::string& list);
    HttpReply paced(const HttpRequest& request);
    std::string digestHeader(const std::string& challenge, const std::string& method, const std::string& uri) const;

    HttpClient http_;
    std::string user_;
    std::string password_;
    std::chrono::milliseconds spacing_;
    std::string base_;
    std::mutex gate_;
    std::optional<std::chrono::steady_clock::time_point> last_;
};

/// RFC 2617 MD5 digest response; `qop` nullopt means the legacy form without nc/cnonce.
std::string digestResponse(const std::string& user, const std::string& password, const std::string& realm,
                           const std::string& method, const std::string& uri, const std::string& nonce,
                           const std::string& nc, const std::string& cnonce, const std::optional<std::string>& qop);

/// Loves on ListenBrainz: a favourite song is loved, un-favouriting clears it. Uses the account's user token.
class ListenBrainz {
public:
    explicit ListenBrainz(std::string token, std::string baseUrl = "https://api.listenbrainz.org/1");

    /// The account's user name if the token is valid, else nullopt.
    std::optional<std::string> validate();
    void love(const std::string& recordingId, bool on);

private:
    HttpClient http_;
    std::string token_;
    std::string base_;
};

}  // namespace apollo::services
