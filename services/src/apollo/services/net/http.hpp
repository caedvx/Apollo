// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace apollo::services {

using Pairs = std::vector<std::pair<std::string, std::string>>;

struct HttpRequest {
    std::string method = "GET";
    /// Without a query string; put parameters in `query` so they are encoded properly ('+' included).
    std::string url;
    Pairs query;
    Pairs headers;
    std::string body;
    std::chrono::milliseconds timeout{15'000};
};

struct HttpReply {
    int status = 0;
    std::string body;
    Pairs headers;
    /// Case-insensitive header lookup.
    std::optional<std::string> header(std::string_view name) const;
};

/// Blocking HTTP for worker threads; never call it on the UI thread. Network failures, timeouts and a stopped
/// current job (see cancel.hpp) throw ApiError; HTTP error statuses are returned, not thrown. Redirects are
/// followed. Safe to use from several threads at once: each thread gets its own connection pool.
class HttpClient {
public:
    HttpReply send(const HttpRequest& request);
    HttpReply get(const std::string& url, const Pairs& query = {}, const Pairs& headers = {});
    /// POST with an application/x-www-form-urlencoded body.
    HttpReply postForm(const std::string& url, const Pairs& form, const Pairs& headers = {});

    /// key=value&... with every byte outside [A-Za-z0-9-._~] percent-encoded.
    static std::string encodeQuery(const Pairs& pairs);
};

}  // namespace apollo::services
