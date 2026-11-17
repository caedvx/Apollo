// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo::ui::album_tracks {

/// One line of an album's track list: a "Disc N" heading or a song (its index in the album's song list).
struct Line {
    enum class Kind { Disc, Song };
    Kind kind;
    /// Disc: the disc number; Song: index into the album's songs.
    int value;
    bool operator==(const Line&) const = default;
};

/// The songs in server order, with a disc heading before each disc's first song, but only when the album has more
/// than one disc number (Pages AlbumPage tracks).
std::vector<Line> lines(const std::vector<Song>& songs);

/// Sum of the known durations.
int totalSeconds(const std::vector<Song>& songs);

/// "12 songs" (or "1 song").
QString songCount(int count);

/// What sits under the title: year, genre, song count and total time, " · " between them.
QString facts(const AlbumWithSongs& album);

/// The file format of the first song: "FLAC · 44.1 kHz · 24-bit", empty when unknown.
QString format(const std::vector<Song>& songs);

}  // namespace apollo::ui::album_tracks
