// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/artists/artist_grouping.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <unordered_set>
#include <utility>

#include <nlohmann/json.hpp>

namespace apollo {

ArtistAliases::ArtistAliases(std::unordered_map<std::string, std::string> primaryOf,
                             std::unordered_map<std::string, std::vector<std::string>> membersOf,
                             std::unordered_map<std::string, std::string> nameOf)
    : primaryOf_(std::move(primaryOf)), membersOf_(std::move(membersOf)), nameOf_(std::move(nameOf)) {}

std::string ArtistAliases::primary(const std::string& id) const {
    auto it = primaryOf_.find(id);
    return it == primaryOf_.end() ? id : it->second;
}

std::vector<std::string> ArtistAliases::members(const std::string& id) const {
    auto it = membersOf_.find(primary(id));
    return it == membersOf_.end() ? std::vector<std::string>{id} : it->second;
}

std::optional<std::string> ArtistAliases::name(const std::string& id) const {
    auto it = nameOf_.find(primary(id));
    if (it == nameOf_.end()) return std::nullopt;
    return it->second;
}

std::unordered_map<std::string, std::string> ArtistAliases::names() const {
    std::unordered_map<std::string, std::string> out;
    for (const auto& [id, primaryId] : primaryOf_) {
        auto it = nameOf_.find(primaryId);
        if (it != nameOf_.end() && !it->second.empty()) out[id] = it->second;
    }
    return out;
}

std::unordered_map<std::string, std::string> ArtistAliases::byName() const {
    std::unordered_map<std::string, std::string> out;
    for (const auto& [id, n] : nameOf_) out[n] = id;
    return out;
}

ArtistAliases ArtistAliases::empty() { return ArtistAliases{}; }

namespace artist_grouping {

ArtistAliases group(const std::vector<Artist>& artists,
                    const std::unordered_map<std::string, std::vector<Candidate>>& candidatesByName) {
    std::unordered_map<std::string, std::string> identity;
    std::vector<std::pair<const Artist*, std::vector<Candidate>>> ambiguous;
    for (const auto& a : artists) {
        if (a.musicBrainzId) {
            identity[a.id] = *a.musicBrainzId;
            continue;
        }
        std::vector<Candidate> strong;
        if (auto it = candidatesByName.find(a.name); it != candidatesByName.end()) {
            std::ranges::copy_if(it->second, std::back_inserter(strong), [](const Candidate& c) { return c.score >= STRONG; });
        }
        std::ranges::stable_sort(strong, std::greater<>{}, &Candidate::score);
        if (strong.empty()) continue;
        if (strong.size() == 1 || strong[0].score - strong[1].score >= CLEAR_GAP) {
            identity[a.id] = strong[0].mbid;
        } else {
            ambiguous.emplace_back(&a, std::move(strong));
        }
    }

    std::unordered_set<std::string> known;
    for (const auto& [id, mbid] : identity) known.insert(mbid);
    for (const auto& [a, strong] : ambiguous) {
        auto inLibrary = std::ranges::find_if(strong, [&](const Candidate& c) { return known.contains(c.mbid); });
        identity[a->id] = (inLibrary != strong.end() ? *inLibrary : strong[0]).mbid;
    }

    std::unordered_map<std::string, std::string> primaryOf;
    std::unordered_map<std::string, std::vector<std::string>> membersOf;
    std::unordered_map<std::string, std::string> nameOf;

    std::vector<std::string> keys;
    std::unordered_map<std::string, std::vector<Artist>> byIdentity;
    for (const auto& a : artists) {
        auto it = identity.find(a.id);
        std::string key = it != identity.end() ? it->second : "solo:" + a.id;
        auto [slot, inserted] = byIdentity.try_emplace(key);
        if (inserted) keys.push_back(key);
        slot->second.push_back(a);
    }
    for (const auto& key : keys) {
        auto ordered = byIdentity[key];
        std::ranges::stable_sort(ordered, [](const Artist& x, const Artist& y) {
            int cx = x.albumCount.value_or(0), cy = y.albumCount.value_or(0);
            if (cx != cy) return cx > cy;
            return x.name < y.name;
        });
        const Artist& primary = ordered.front();
        auto& members = membersOf[primary.id];
        for (const auto& a : ordered) {
            members.push_back(a.id);
            primaryOf[a.id] = primary.id;
        }
        nameOf[primary.id] = primary.name;
    }
    return ArtistAliases{std::move(primaryOf), std::move(membersOf), std::move(nameOf)};
}

std::vector<Candidate> parseMusicBrainzSearch(std::string_view body) {
    auto root = nlohmann::json::parse(body, nullptr, false);
    std::vector<Candidate> out;
    if (!root.is_object() || !root.contains("artists") || !root["artists"].is_array()) return out;
    for (const auto& a : root["artists"]) {
        if (!a.is_object() || !a.contains("id") || !a["id"].is_string()) continue;
        int score = a.contains("score") && a["score"].is_number_integer() ? a["score"].get<int>() : 0;
        out.push_back(Candidate{a["id"].get<std::string>(), score});
    }
    return out;
}

}  // namespace artist_grouping
}  // namespace apollo
