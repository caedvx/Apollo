// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <string>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/songs_order.hpp"
#include "apollo/ui/scene/virtual_view.hpp"

namespace apollo::ui {

struct PageEnv;
class ClampedText;
class Glass;
class HoverBackground;
class Icon;
class IconButton;
class RoundedRect;
class Text;

namespace cd {
class JewelCase;
}

namespace player {
class RatingStars;
}

// The Songs page's album runs (SongsPage AlbumRun and RunTrack).

/// Items of different heights one under another, `gap` apart, only the visible ones built (a VirtualList whose
/// rows each have their own height). Items are as wide as the content.
class RunList : public VirtualView {
    Q_OBJECT

public:
    explicit RunList(QQuickItem* parent = nullptr);

    /// One height per item; sets the count too.
    void setHeights(std::vector<double> heights);
    void setGap(double gap);
    /// Where item `index` starts, measured from the first item's top.
    double top(int index) const;

protected:
    double itemsHeight() const override;
    virtual_layout::Range itemsIn(double top, double bottom, int overscan) const override;
    QRectF itemRect(int index) const override;

private:
    std::vector<double> heights_;
    /// tops_[i] is where item i starts; filled from heights_ and the gap.
    std::vector<double> tops_;
    double gap_ = 0;
};

/// One song in an album run (SongsPage RunTrack): a row 38 px tall with the track number, the title, five stars
/// and a heart (each on hover or when set) and the time at the end. The playing song is lit, its title bold and a
/// mark stands in for its number. clicked() plays it; right click asks for the song menu.
class RunTrack : public ContextPressable {
    Q_OBJECT

public:
    static constexpr double HEIGHT = 38;

    explicit RunTrack(UiContext& ui, QQuickItem* parent = nullptr);

    void setSong(const Song& song);
    const Song& song() const { return song_; }
    void setPlaying(bool playing);
    bool playing() const { return playing_; }
    void setStarred(bool starred);
    bool starred() const { return starred_; }
    void setRating(int rating);
    int rating() const { return rating_; }

    IconButton* heart() const { return heart_; }
    player::RatingStars* stars() const { return stars_; }

signals:
    void starToggled(bool starred);
    void rated(int rating);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();
    void restyle();

    Song song_;
    bool playing_ = false;
    bool starred_ = false;
    int rating_ = 0;
    RoundedRect* highlight_;
    HoverBackground* hover_;
    Text* number_;
    Icon* playingMark_;
    Text* title_;
    player::RatingStars* stars_;
    IconButton* heart_;
    Text* duration_;
};

/// One album's songs on one glass card, the way the back of a CD reads (SongsPage AlbumRun): its case, title and
/// "artist · year" on the left, the tracks beside it. The case plays the album alone; a track plays the whole list
/// from itself. Right click on either asks for the album's or the song's menu.
class AlbumRunCard : public QQuickItem {
    Q_OBJECT

public:
    AlbumRunCard(PageEnv& env, QQuickItem* parent = nullptr);

    /// Shows `run` of the page's `ordered` songs; `playingId` is the playing song's id (or empty).
    void setRun(const std::vector<Song>& ordered, SongsRun run, const std::string& playingId);
    SongsRun run() const { return run_; }
    Pressable* caseButton() const { return caseButton_; }
    cd::JewelCase* jewelCase() const { return case_; }
    /// The rows in use, in order.
    std::vector<RunTrack*> tracks() const;

    /// Height of the card for `run`, which starts with `first`: the taller of the case column and the tracks.
    static double heightFor(const Song& first, int songCount);

signals:
    /// The case was clicked: play the run alone.
    void playRun();
    /// A track was clicked; `index` is its place in the page's ordered songs.
    void playFrom(int index);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    RunTrack* track(size_t i);
    void layout();

    PageEnv& env_;
    SongsRun run_;
    Album album_;
    Glass* glass_;
    ContextPressable* caseButton_;
    cd::JewelCase* case_;
    ClampedText* title_;
    ClampedText* detail_;
    /// Rows made so far; only the first run_.size are shown, the rest wait for a longer album.
    std::vector<RunTrack*> tracks_;
};

/// The album a run of songs comes from, as far as its first song tells.
Album runAlbum(const Song& first, int songCount);

}  // namespace apollo::ui
