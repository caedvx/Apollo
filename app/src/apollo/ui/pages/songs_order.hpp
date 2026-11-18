// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QStringList>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo::ui {

/// The Songs page's orders (SongsPage SongSort).
enum class SongSort { Artist, Album, Year };

/// "Artist", "Album", "Year", in SongSort order.
QStringList songSortLabels();

/// One album's songs, side by side in SongsArrangement::ordered: the first one's index and how many.
struct SongsRun {
    int start = 0;
    int size = 0;
    bool operator==(const SongsRun&) const = default;
};

struct SongsArrangement {
    /// Every song in play order: sorted, then each album's songs kept together in disc and track order.
    std::vector<Song> ordered;
    /// The album runs, in order; each is one card on the page.
    std::vector<SongsRun> runs;
};

/// Sorts the library the way SongsPage does: by `sort`, then an album keeps its songs together, placed where its
/// first song fell, even when its songs credit different artists.
SongsArrangement arrangeSongs(const std::vector<Song>& songs, SongSort sort);

}  // namespace apollo::ui
