// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointF>
#include <QQuickItem>
#include <QString>

#include "apollo/model/models.hpp"
#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/scene/rounded_image.hpp"

namespace apollo::ui {

namespace player {
class RatingStars;
}

struct UiContext;
class CoverLoader;
class HoverBackground;
class Icon;
class IconButton;
class PillButton;
class RoundedRect;
class Text;
class Tween;

// The pieces library pages are made of (port of LibraryWidgets, Library and Cover).

/// A cover from the CoverLoader in a rounded box (6 px by default) on a Surface3 placeholder. Asks for a size to
/// suit its own size and the screen, fades the art in when it arrives later, and swaps in a sharper copy if it grows.
class CoverImage : public RoundedImage {
    Q_OBJECT

public:
    explicit CoverImage(CoverLoader& covers, QQuickItem* parent = nullptr);

    /// Empty shows just the placeholder. With the album (and artist) known, a cover drawn large is described to the
    /// loader so it can look for better art (Cover album/artist).
    void setCover(const QString& coverArt, const QString& album = {}, const QString& artist = {});
    const QString& cover() const { return cover_; }

    /// The size asked of the loader for a side of `logical` px at `dpr`: rounded up to a few steps so covers of
    /// nearly the same size share one cached copy.
    static int requestSize(double logical, double dpr);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    void fetch();

    CoverLoader& covers_;
    QString cover_;
    QString album_;
    QString artist_;
    int requested_ = 0;
    Tween* reveal_;
};

/// A Pressable that also reports right clicks (MixMenu WithContextMenu) instead of treating them as clicks.
class ContextPressable : public Pressable {
    Q_OBJECT

public:
    explicit ContextPressable(QQuickItem* parent = nullptr);

signals:
    /// Right button pressed at `scenePos` (window coordinates): open a ContextMenu there.
    void contextRequested(QPointF scenePos);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
};

/// An album in a grid: square cover that lifts 4 px on hover with a round play button, the title and
/// "artist · year" under it. clicked() opens it, playClicked() plays it.
class AlbumTile : public ContextPressable {
    Q_OBJECT

public:
    explicit AlbumTile(UiContext& ui, QQuickItem* parent = nullptr);

    void setAlbum(const Album& album);
    const Album& album() const { return album_; }
    /// Hide the play button (e.g. where playing makes no sense).
    void setPlayable(bool playable);

    /// Height of a tile `width` wide, for VirtualGrid::setTileHeight.
    static double heightFor(double width);

signals:
    void playClicked();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    Album album_;
    bool playable_ = true;
    QQuickItem* lift_;
    CoverImage* cover_;
    Pressable* play_;
    Text* title_;
    Text* detail_;
    Tween* liftTween_;
    Tween* playShown_;
};

/// A song as a row of a list (Library SongRow): number (or a playing mark), optional cover thumb, title over the
/// artist (and album), five rating stars and a heart (each on hover, or when set), and the duration in Geist Mono.
/// clicked() plays it.
class SongRow : public ContextPressable {
    Q_OBJECT

public:
    explicit SongRow(UiContext& ui, QQuickItem* parent = nullptr);

    /// `number` is what the first column shows (track number on an album, position in a list).
    void setSong(const Song& song, int number);
    const Song& song() const { return song_; }
    /// The cover thumb and "artist · album" under the title, for lists mixing albums.
    void setShowAlbum(bool show);
    /// The playing song: lit background, bold title, a mark instead of the number.
    void setPlaying(bool playing);
    void setStarred(bool starred);
    bool starred() const { return starred_; }
    void setRating(int rating);
    int rating() const { return rating_; }
    /// Rows without stars (the playlist and favourites tiles in the old app have none). On by default.
    void setRatable(bool ratable);

    /// Row height including the 1 px gap above and below, for VirtualList::setRowHeight.
    static double heightFor(bool showAlbum);

signals:
    /// The heart was clicked; `starred` is the new state (already shown).
    void starToggled(bool starred);
    /// A star was clicked; `rating` is the new rating, 0 when the current one was clicked again (already shown).
    void rated(int rating);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();
    void restyleHeart();

    Song song_;
    bool showAlbum_ = false;
    bool playing_ = false;
    bool starred_ = false;
    bool ratable_ = true;
    int rating_ = 0;
    RoundedRect* highlight_;
    HoverBackground* hover_;
    Text* number_;
    Icon* playingMark_;
    CoverImage* cover_;
    Text* title_;
    Text* detail_;
    IconButton* heart_;
    player::RatingStars* stars_;
    Text* duration_;
};

/// A section heading with optional muted trailing text (LibraryWidgets SectionTitle). Sizes itself.
class SectionTitle : public QQuickItem {
    Q_OBJECT

public:
    explicit SectionTitle(const QString& title, const QString& trailing = {}, QQuickItem* parent = nullptr);
    void setTitle(const QString& title);
    void setTrailing(const QString& trailing);

private:
    void layout();

    Text* title_;
    Text* trailing_;
};

/// A page's title row (LibraryWidgets PageTitle): big title, muted subtitle, and action buttons on the right,
/// bottom-aligned. Set its width; its implicit height follows the content.
class PageHeader : public QQuickItem {
    Q_OBJECT

public:
    PageHeader(UiContext& ui, const QString& title, const QString& subtitle = {}, QQuickItem* parent = nullptr);

    void setTitle(const QString& title);
    void setSubtitle(const QString& subtitle);
    /// Adds a pill button to the actions row; connect to its clicked().
    PillButton* addAction(const QString& text, const QString& icon = {}, bool primary = false);
    IconButton* addIconAction(const QString& icon, const QString& description);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    UiContext& ui_;
    Text* title_;
    Text* subtitle_;
    QQuickItem* actions_;
};

/// "3:07" (Format formatTime).
QString formatDuration(int seconds);

}  // namespace apollo::ui
