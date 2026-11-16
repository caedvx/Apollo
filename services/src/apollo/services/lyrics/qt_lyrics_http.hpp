// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "apollo/lyrics/lyrics_finder.hpp"
#include "apollo/services/net/http.hpp"

namespace apollo::services {

/// LyricsFinder's transport. Unreachable servers and a stopped job throw ApiError (see HttpClient).
class QtLyricsHttp : public LyricsHttp {
public:
    std::optional<HttpResponse> get(const std::string& url,
                                    const std::vector<std::pair<std::string, std::string>>& query,
                                    const std::vector<std::pair<std::string, std::string>>& headers) override;

private:
    HttpClient http_;
};

}  // namespace apollo::services
