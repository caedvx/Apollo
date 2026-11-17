// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/home_sort.hpp"

#include <algorithm>
#include <cctype>

#include "apollo/library/album_order.hpp"

namespace apollo::ui::home_sort {

QString label(HomeSort sort) {
    switch (sort) {
        case HomeSort::ArtistChrono: return QStringLiteral("Artist (chronological)");
        case HomeSort::Name: return QStringLiteral("A–Z");
        case HomeSort::ArtistAZ: return QStringLiteral("Artist A–Z");
        case HomeSort::Newest: return QStringLiteral("Recently added");
        case HomeSort::Frequent: return QStringLiteral("Most played");
        case HomeSort::Random: return QStringLiteral("Random");
        case HomeSort::Favourites: return QStringLiteral("Favourites");
        case HomeSort::TopRated: return QStringLiteral("Top rated");
    }
    return {};
}

QString apiType(HomeSort sort) {
    switch (sort) {
        case HomeSort::ArtistChrono:
        case HomeSort::ArtistAZ: return QStringLiteral("alphabeticalByArtist");
        case HomeSort::Name: return QStringLiteral("alphabeticalByName");
        case HomeSort::Newest: return QStringLiteral("newest");
        case HomeSort::Frequent: return QStringLiteral("frequent");
        case HomeSort::Random: return QStringLiteral("random");
        case HomeSort::Favourites: return QStringLiteral("starred");
        case HomeSort::TopRated: return QStringLiteral("highest");
    }
    return {};
}

namespace {

// the old app's lowercase().removePrefix("the "), ASCII only.
std::string artistKey(const Album& album, const std::unordered_map<std::string, std::string>& names) {
    std::string name = album.artist.value_or("");
    if (album.artistId) {
        if (auto it = names.find(*album.artistId); it != names.end()) name = it->second;
    }
    std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (name.starts_with("the ")) name.erase(0, 4);
    return name;
}

}  // namespace

std::vector<Album> arrange(HomeSort sort, std::vector<Album> albums,
                           const std::unordered_map<std::string, std::string>& names) {
    switch (sort) {
        case HomeSort::ArtistChrono: return album_order::chronologicalByArtist(albums, names);
        case HomeSort::TopRated: return album_order::topRatedChronological(albums, names);
        case HomeSort::ArtistAZ:
            std::ranges::stable_sort(albums, [&names](const Album& a, const Album& b) {
                const std::string ka = artistKey(a, names);
                const std::string kb = artistKey(b, names);
                if (ka != kb) return ka < kb;
                return a.year.value_or(0) < b.year.value_or(0);
            });
            return albums;
        default: return albums;
    }
}

int resumeIndex(const std::vector<Album>& albums, const std::string& albumId, int fallback) {
    if (albums.empty()) return 0;
    for (size_t i = 0; i < albums.size(); ++i) {
        if (albums[i].id == albumId) return static_cast<int>(i);
    }
    return std::clamp(fallback, 0, static_cast<int>(albums.size()) - 1);
}

}  // namespace apollo::ui::home_sort
