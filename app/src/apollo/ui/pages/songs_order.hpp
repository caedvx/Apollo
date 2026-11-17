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

/// One row of the Songs list: an album's heading, or one of its songs. `song` indexes SongsArrangement::ordered
/// (for a heading, the run's first song).
struct SongsLine {
    bool heading = false;
    int song = 0;
    /// The album run this line belongs to: its first song and how many it has.
    int runStart = 0;
    int runSize = 0;
    bool operator==(const SongsLine&) const = default;
};

struct SongsArrangement {
    /// Every song in play order: sorted, then each album's songs kept together in disc and track order.
    std::vector<Song> ordered;
    /// A heading before each album run, then its songs.
    std::vector<SongsLine> lines;
};

/// Sorts the library the way SongsPage does: by `sort`, then an album keeps its songs together, placed where its
/// first song fell, even when its songs credit different artists.
SongsArrangement arrangeSongs(const std::vector<Song>& songs, SongSort sort);

}  // namespace apollo::ui
