// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/artists/artist_aliases_json.hpp"

#include <nlohmann/json.hpp>

namespace apollo {
namespace {

using Json = nlohmann::ordered_json;

std::optional<Candidate> candidateFromJson(const Json& j) {
    if (!j.is_object()) return std::nullopt;
    auto mbid = j.find("mbid");
    auto score = j.find("score");
    if (mbid == j.end() || !mbid->is_string()) return std::nullopt;
    if (score == j.end() || !score->is_number_integer()) return std::nullopt;
    return Candidate{.mbid = mbid->get<std::string>(), .score = score->get<int>()};
}

}  // namespace

std::string artistCacheToJson(const ArtistCache& cache) {
    Json root = Json::object();
    for (const auto& [name, candidates] : cache) {
        Json list = Json::array();
        for (const auto& c : candidates) list.push_back(Json{{"mbid", c.mbid}, {"score", c.score}});
        root[name] = std::move(list);
    }
    return root.dump(4, ' ', false, Json::error_handler_t::replace);
}

std::optional<ArtistCache> artistCacheFromJson(std::string_view text) {
    Json root = Json::parse(text.begin(), text.end(), nullptr, false);
    if (!root.is_object()) return std::nullopt;
    ArtistCache out;
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (!it.value().is_array()) return std::nullopt;
        std::vector<Candidate> candidates;
        for (const auto& c : it.value()) {
            auto candidate = candidateFromJson(c);
            if (!candidate) return std::nullopt;
            candidates.push_back(std::move(*candidate));
        }
        out.emplace_back(it.key(), std::move(candidates));
    }
    return out;
}

std::unordered_map<std::string, std::vector<Candidate>> candidatesByName(const ArtistCache& cache) {
    return {cache.begin(), cache.end()};
}

}  // namespace apollo
