// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QFont>
#include <QString>
#include <QStringList>
#include <optional>
#include <string>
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

/// What sits under the title after the artist's name: year, song count and total time, " · " between them
/// (Pages AlbumPage facts; the page draws the artist itself, as a link).
QString facts(const AlbumWithSongs& album);

/// Under a track tile's title: the time, and the song's artist when it isn't the album's ("3:07 · Guest").
QString tileDetail(const Song& song, const std::optional<std::string>& albumArtist);

/// `text` broken into lines at most `width` wide, at most `maxLines` of them; the last is cut short with "…" when
/// text is left over (the old UI toolkit Text maxLines + TextOverflow.Ellipsis). A width of 0 or less keeps one line.
QStringList wrap(const QString& text, const QFont& font, double width, int maxLines);

/// The file format of the first song: "FLAC · 44.1 kHz · 24-bit", empty when unknown.
QString format(const std::vector<Song>& songs);

}  // namespace apollo::ui::album_tracks
