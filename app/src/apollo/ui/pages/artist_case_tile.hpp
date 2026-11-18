// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "apollo/model/models.hpp"
#include "apollo/ui/library/widgets.hpp"

namespace apollo::ui {

struct UiContext;
class Pressable;
class Text;
class Tween;

namespace cd {
class JewelCase;
}

/// An album in the Artist page's grid as a jewel case (Library AlbumTile): the case facing you, no spines; on
/// hover it rises 4 px, turns up to 7° toward the pointer and shows a round play button in its corner. The title
/// and "artist · year" sit under it. clicked() opens the album, playClicked() plays it.
class AlbumCaseTile : public ContextPressable {
    Q_OBJECT

public:
    explicit AlbumCaseTile(UiContext& ui, QQuickItem* parent = nullptr);

    void setAlbum(const Album& album);
    const Album& album() const { return album_; }
    cd::JewelCase* jewelCase() const { return case_; }
    Pressable* playButton() const { return play_; }

    /// Height of a tile `width` wide, for VirtualGrid::setTileHeight.
    static double heightFor(double width);
    /// The turn for a pointer at `share` (0 left … 1 right) of the tile's width: ±7°.
    static double tiltFor(double share);

signals:
    void playClicked();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void hoverMoveEvent(QHoverEvent* event) override;

private:
    void layout();
    void aim();

    Album album_;
    double pointer_ = 0.5;
    QQuickItem* lift_;
    cd::JewelCase* case_;
    Pressable* play_;
    Text* title_;
    Text* detail_;
    Tween* liftTween_;
    Tween* tilt_;
    Tween* playShown_;
};

}  // namespace apollo::ui
