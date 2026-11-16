// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include <nlohmann/json_fwd.hpp>

#include "apollo/lyrics/lyrics.hpp"
#include "apollo/services/net/http.hpp"

namespace apollo::services {

struct WordRecord {
    std::string songId;
    std::string status;
    std::optional<Lyrics> lyrics;
    std::int64_t version{};
    bool operator==(const WordRecord&) const = default;
};

struct WordsResponse {
    std::string status;
    std::optional<WordRecord> record;
    bool operator==(const WordsResponse&) const = default;
};

void to_json(nlohmann::json& j, const WordRecord& r);
void from_json(const nlohmann::json& j, WordRecord& r);
void from_json(const nlohmann::json& j, WordsResponse& r);

/// The aligner is on the same host as Navidrome locally, otherwise reached over the tailnet.
std::string deriveWordLyricsUrl(const std::string& serverUrl);

/// The word-lyrics aligner's API. Blocking: call it on a worker.
class WordLyricsClient {
public:
    /// Subsonic auth parameters (u, t, s, ...), asked for on every request.
    using Auth = std::function<Pairs()>;

    WordLyricsClient(std::string baseUrl, Auth auth);

    /// nullopt on any failure (unreachable, error status, bad JSON). Throws ApiError("Cancelled") only when the
    /// current job has been stopped.
    std::optional<WordsResponse> get(const std::string& songId);
    /// Asks the aligner to do this song next. Failures are ignored, except a stopped job, as for get().
    void prioritise(const std::string& songId);

private:
    std::string url(const std::string& action, const std::string& songId) const;

    std::string baseUrl_;
    Auth auth_;
    HttpClient http_;
};

}  // namespace apollo::services
