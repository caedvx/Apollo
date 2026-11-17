// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/songs_order.hpp"

#include <QString>
#include <algorithm>
#include <string>
#include <tuple>
#include <unordered_map>

namespace apollo::ui {

namespace {

/// What the comparisons read, worked out once per song instead of once per comparison.
struct SortKey {
    QString artist;
    QString album;
    int disc = 0;
    int track = 0;
    int year = 0;
};

QString lower(const std::optional<std::string>& text) { return text ? QString::fromStdString(*text).toLower() : QString(); }

}  // namespace

QStringList songSortLabels() { return {QStringLiteral("Artist"), QStringLiteral("Album"), QStringLiteral("Year")}; }

SongsArrangement arrangeSongs(const std::vector<Song>& songs, SongSort sort) {
    std::vector<SortKey> keys;
    keys.reserve(songs.size());
    for (const Song& s : songs) {
        keys.push_back({lower(s.artist), lower(s.album), s.discNumber.value_or(0), s.track.value_or(0), s.year.value_or(0)});
    }

    // Sort positions, not songs: cheaper to move, and the keys stay where they are.
    std::vector<int> order(songs.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    auto before = [&](int a, int b) {
        const SortKey& x = keys[static_cast<size_t>(a)];
        const SortKey& y = keys[static_cast<size_t>(b)];
        // std::tie compares field by field, like the old app's compareBy(...).thenBy(...).
        switch (sort) {
            case SongSort::Artist: return std::tie(x.artist, x.album, x.disc, x.track) < std::tie(y.artist, y.album, y.disc, y.track);
            case SongSort::Album: return std::tie(x.album, x.disc, x.track) < std::tie(y.album, y.disc, y.track);
            // Newest first: the years swap sides.
            case SongSort::Year: return std::tie(y.year, x.artist, x.album, x.track) < std::tie(x.year, y.artist, y.album, y.track);
        }
        return false;
    };
    // Stable, as the old app's sortedWith: equal songs keep the server's order.
    std::stable_sort(order.begin(), order.end(), before);

    // Group by album (a song without one is its own group), groups in the order their first song appeared.
    std::vector<std::vector<int>> groups;
    std::unordered_map<std::string, size_t> groupOf;
    for (int i : order) {
        const Song& s = songs[static_cast<size_t>(i)];
        const std::string& key = s.albumId ? *s.albumId : s.id;
        auto [at, added] = groupOf.try_emplace(key, groups.size());
        if (added) groups.emplace_back();
        groups[at->second].push_back(i);
    }

    SongsArrangement out;
    out.ordered.reserve(songs.size());
    for (std::vector<int>& group : groups) {
        std::stable_sort(group.begin(), group.end(), [&](int a, int b) {
            const SortKey& x = keys[static_cast<size_t>(a)];
            const SortKey& y = keys[static_cast<size_t>(b)];
            return std::tie(x.disc, x.track) < std::tie(y.disc, y.track);
        });
        for (int i : group) out.ordered.push_back(songs[static_cast<size_t>(i)]);
    }

    // Runs of neighbours with the same album id (as the old app compares them: two songs without one share a run).
    const int count = static_cast<int>(out.ordered.size());
    int start = 0;
    for (int i = 1; i <= count; ++i) {
        if (i < count && out.ordered[static_cast<size_t>(i)].albumId == out.ordered[static_cast<size_t>(start)].albumId) continue;
        const int size = i - start;
        out.lines.push_back({.heading = true, .song = start, .runStart = start, .runSize = size});
        for (int s = start; s < i; ++s) out.lines.push_back({.heading = false, .song = s, .runStart = start, .runSize = size});
        start = i;
    }
    return out;
}

}  // namespace apollo::ui
