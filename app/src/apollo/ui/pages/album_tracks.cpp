// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/album_tracks.hpp"

#include <QFontMetricsF>
#include <QStringList>
#include <QTextLayout>
#include <set>

#include "apollo/ui/library/widgets.hpp"

namespace apollo::ui::album_tracks {

std::vector<Line> lines(const std::vector<Song>& songs) {
    std::set<int> discs;
    for (const Song& song : songs) {
        if (song.discNumber) discs.insert(*song.discNumber);
    }
    const bool headings = discs.size() > 1;

    std::vector<Line> out;
    for (size_t i = 0; i < songs.size(); ++i) {
        const Song& song = songs[i];
        const bool newDisc = i == 0 || songs[i - 1].discNumber != song.discNumber;
        if (headings && newDisc && song.discNumber) out.push_back({Line::Kind::Disc, *song.discNumber});
        out.push_back({Line::Kind::Song, static_cast<int>(i)});
    }
    return out;
}

int totalSeconds(const std::vector<Song>& songs) {
    int total = 0;
    for (const Song& song : songs) total += song.durationSec.value_or(0);
    return total;
}

QString songCount(int count) {
    return count == 1 ? QStringLiteral("1 song") : QStringLiteral("%1 songs").arg(count);
}

QString facts(const AlbumWithSongs& album) {
    QStringList parts;
    if (album.album.year) parts << QString::number(*album.album.year);
    parts << songCount(static_cast<int>(album.songs.size()));
    parts << formatDuration(totalSeconds(album.songs));
    return parts.join(QStringLiteral(" · "));
}

QString tileDetail(const Song& song, const std::optional<std::string>& albumArtist) {
    QStringList parts;
    if (song.durationSec) parts << formatDuration(*song.durationSec);
    if (song.artist && song.artist != albumArtist) parts << QString::fromStdString(*song.artist);
    return parts.join(QStringLiteral(" · "));
}

QStringList wrap(const QString& text, const QFont& font, double width, int maxLines) {
    if (width <= 0 || maxLines <= 1) {
        return {width > 0 ? QFontMetricsF(font).elidedText(text, Qt::ElideRight, width) : text};
    }
    QStringList lines;
    QTextLayout layout(text, font);
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
        if (lines.size() == maxLines - 1) {
            // The last line we may use takes everything left, cut short if it doesn't fit.
            const QString rest = text.mid(line.textStart()).trimmed();
            lines << QFontMetricsF(font).elidedText(rest, Qt::ElideRight, width);
            break;
        }
        lines << text.mid(line.textStart(), line.textLength()).trimmed();
    }
    layout.endLayout();
    return lines;
}

QString format(const std::vector<Song>& songs) {
    if (songs.empty()) return {};
    const Song& first = songs.front();
    QStringList parts;
    if (first.suffix && !first.suffix->empty()) parts << QString::fromStdString(*first.suffix).toUpper();
    // 44100 -> "44.1 kHz", 48000 -> "48 kHz".
    if (first.samplingRate) parts << QString::number(*first.samplingRate / 1000.0, 'g', 6) + QStringLiteral(" kHz");
    if (first.bitDepth) parts << QStringLiteral("%1-bit").arg(*first.bitDepth);
    return parts.join(QStringLiteral(" · "));
}

}  // namespace apollo::ui::album_tracks
