// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/lyrics/qt_lyrics_http.hpp"

namespace apollo::services {

std::optional<HttpResponse> QtLyricsHttp::get(const std::string& url,
                                              const std::vector<std::pair<std::string, std::string>>& query,
                                              const std::vector<std::pair<std::string, std::string>>& headers) {
    HttpReply reply = http_.get(url, query, headers);
    return HttpResponse{reply.status, std::move(reply.body)};
}

}  // namespace apollo::services
