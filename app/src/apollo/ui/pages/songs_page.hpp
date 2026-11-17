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
class SongsHeader;
class VirtualList;

/// Every song in the library (port of SongsPage SongsScreen). Loads the whole library with a running count,
/// sorts it by artist, album or year, and lists it album by album: a heading row per album (click plays the album),
/// then its tracks (click plays the whole list from that song). The header (title, count, sort, Shuffle all) sits on
/// the shell's glass and gets out of the way once the list is scrolled.
class SongsPage : public Page {
    Q_OBJECT

public:
    SongsPage(PageEnv& env, QQuickItem* parent = nullptr);
    ~SongsPage() override;

    bool pageKey(int key) override;

    void setSort(SongSort sort);
    SongSort sort() const { return sort_; }
    /// The songs in play order and the rows shown (tests).
    const SongsArrangement& arrangement() const { return arranged_; }
    VirtualList* list() const { return list_; }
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
    void playLine(int line);
    void onPlayerChanged();

    PageEnv& env_;
    VirtualList* list_;
    /// Ours while it is on screen; the shell owns (and deletes) it once claimed.
    QPointer<SongsHeader> header_;
    std::vector<Song> songs_;
    SongsArrangement arranged_;
    SongSort sort_ = SongSort::Artist;
    int loaded_ = 0;
    bool done_ = false;
    bool failed_ = false;
    /// The most room the header ever took, kept while it is hidden so the songs don't jump up when it goes.
    double room_ = 0;
    std::string playingId_;
};

}  // namespace apollo::ui
