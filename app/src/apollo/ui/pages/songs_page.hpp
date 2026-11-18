// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointer>
#include <QString>
#include <string>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/pages/songs_order.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class RunList;
class SongsHeader;

/// Every song in the library (port of SongsPage SongsScreen). Loads the whole library, or one genre's songs, with
/// a running count, sorts it by artist, album or year, and lists it album by album: each album is a glass card with
/// its jewel case (click plays the album) beside its tracks (click plays the whole list from that song). The header
/// (title, count, sort, Shuffle all, and the genre chips once the server has listed its genres) sits on the shell's
/// glass and gets out of the way once the list is scrolled.
class SongsPage : public Page {
    Q_OBJECT

public:
    SongsPage(PageEnv& env, QQuickItem* parent = nullptr);
    ~SongsPage() override;

    bool pageKey(int key) override;

    void setSort(SongSort sort);
    SongSort sort() const { return sort_; }
    /// Shows only this genre's songs; empty for every song.
    void setGenre(const QString& genre);
    const QString& genre() const { return genre_; }
    const std::vector<Genre>& genres() const { return genres_; }
    /// The songs in play order and the album runs shown (tests).
    const SongsArrangement& arrangement() const { return arranged_; }
    RunList* list() const { return list_; }
    /// "1234 songs", with "…" while loading or " · some couldn't load" (tests).
    QString subtitle() const;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void load();
    void arrange();
    void place();
    void showHeader(bool show);
    SongsHeader* makeHeader();
    void updateHeader();
    void onPlayerChanged();

    PageEnv& env_;
    RunList* list_;
    /// Ours while it is on screen; the shell owns (and deletes) it once claimed.
    QPointer<SongsHeader> header_;
    std::vector<Song> songs_;
    SongsArrangement arranged_;
    SongSort sort_ = SongSort::Artist;
    std::vector<Genre> genres_;
    QString genre_;
    int loaded_ = 0;
    bool done_ = false;
    bool failed_ = false;
    /// The most room the header ever took, kept while it is hidden so the songs don't jump up when it goes.
    double room_ = 0;
    std::string playingId_;
};

}  // namespace apollo::ui
