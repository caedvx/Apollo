// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/library/album_order.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <utility>

namespace apollo::album_order {
namespace {

// ASCII-only lowercase: an approximation of the old app's Unicode-aware lowercase().
std::string sortName(const std::string& name) {
    auto first = name.find_first_not_of(" \t\n\r\f\v");
    if (first == std::string::npos) return "";
    auto last = name.find_last_not_of(" \t\n\r\f\v");
    std::string s = name.substr(first, last - first + 1);
    std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (s.starts_with("the ")) s.erase(0, 4);
    return s;
}

bool yearBefore(const std::optional<int>& a, const std::optional<int>& b) {
    if (a && b) return *a < *b;
    return a.has_value() && !b.has_value();
}

struct ArtistGroup {
    std::string key;
    std::vector<Album> albums;
    std::optional<int> firstYear;
};

}  // namespace

std::vector<Album> chronologicalByArtist(const std::vector<Album>& albums,
                                         const std::unordered_map<std::string, std::string>& names) {
    std::vector<ArtistGroup> groups;
    std::unordered_map<std::string, std::size_t> indexOf;
    for (const auto& album : albums) {
        std::string display = album.artist.value_or("");
        if (album.artistId) {
            if (auto it = names.find(*album.artistId); it != names.end()) display = it->second;
        }
        auto key = sortName(display);
        auto [slot, inserted] = indexOf.try_emplace(key, groups.size());
        if (inserted) groups.push_back(ArtistGroup{key, {}, std::nullopt});
        auto& group = groups[slot->second];
        group.albums.push_back(album);
        if (album.year && (!group.firstYear || *album.year < *group.firstYear)) group.firstYear = album.year;
    }

    std::ranges::stable_sort(groups, [](const ArtistGroup& a, const ArtistGroup& b) {
        if (yearBefore(a.firstYear, b.firstYear)) return true;
        if (yearBefore(b.firstYear, a.firstYear)) return false;
        return a.key < b.key;
    });

    std::vector<Album> out;
    for (auto& group : groups) {
        std::ranges::stable_sort(group.albums, [](const Album& a, const Album& b) {
            if (yearBefore(a.year, b.year)) return true;
            if (yearBefore(b.year, a.year)) return false;
            return sortName(a.name) < sortName(b.name);
        });
        out.insert(out.end(), group.albums.begin(), group.albums.end());
    }
    return out;
}

std::vector<Album> topRatedChronological(const std::vector<Album>& albums,
                                         const std::unordered_map<std::string, std::string>& names) {
    std::vector<std::pair<int, std::vector<Album>>> byRating;
    std::unordered_map<int, std::size_t> indexOf;
    for (const auto& album : albums) {
        int rating = album.userRating.value_or(0);
        auto [slot, inserted] = indexOf.try_emplace(rating, byRating.size());
        if (inserted) byRating.emplace_back(rating, std::vector<Album>{});
        byRating[slot->second].second.push_back(album);
    }
    std::ranges::stable_sort(byRating, std::greater<>{}, &std::pair<int, std::vector<Album>>::first);

    std::vector<Album> out;
    for (const auto& [rating, group] : byRating) {
        auto ordered = chronologicalByArtist(group, names);
        out.insert(out.end(), ordered.begin(), ordered.end());
    }
    return out;
}

}  // namespace apollo::album_order
