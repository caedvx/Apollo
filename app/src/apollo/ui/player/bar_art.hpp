// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QImage>
#include <QQuickItem>

namespace apollo::ui {
class Image;
class Tween;
}  // namespace apollo::ui

namespace apollo::ui::player {

class FrameTicker;

/// Paints a shut jewel case seen straight on, centred in `box` (logical px) at `dpr`: booklet with the cover, frosted
/// hinge on the left, lid lip and glare (port of library/JewelCase3d frontFace at yaw 0).
QImage paintCaseFront(QSizeF box, double dpr, const QImage& cover);
/// The three layers of a printed CD of diameter `size`: the silver base and the overlay stay put under the light,
/// the label band (cover art) turns between them (port of library/Disc drawDisc).
QImage paintDiscBase(double size, double dpr);
QImage paintDiscBand(double size, double dpr, const QImage& cover);
QImage paintDiscOverlay(double size, double dpr);

/// The player bar's art, 76×54: a mini case with its disc peeking out to the right, spinning at one turn per 2.2 s
/// while playing and easing to a stop when paused. Fades out while Now Playing shows the big case.
class BarArt : public QQuickItem {
    Q_OBJECT
public:
    static constexpr double WIDTH = 76;
    static constexpr double HEIGHT = 54;
    static constexpr double SECONDS_PER_TURN = 2.2;

    explicit BarArt(QQuickItem* parent = nullptr);
    void setCover(const QImage& cover);
    void setPlaying(bool playing);
    void setShown(bool shown, bool animate);

private:
    void repaint();
    void frame(std::int64_t dtMs);

    Image* discBase_;
    Image* discBand_;
    Image* discOverlay_;
    Image* case_;
    QImage cover_;
    FrameTicker* ticker_;
    Tween* speed_;
    Tween* fade_;
    bool playing_ = false;
    double turned_ = 0;
};

}  // namespace apollo::ui::player
