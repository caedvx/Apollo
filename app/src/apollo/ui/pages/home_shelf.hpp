// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QSizeF>
#include <QTimer>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/cd/jewel_case.hpp"

namespace apollo::ui {

struct PageEnv;
class IconButton;
class PillButton;
namespace player {
class RatingStars;
}
class Text;

/// The shelf's sizes and motion (CdShelf), kept apart from the item so the tests can check them.
namespace home_shelf {

/// Cases drawn either side of the one facing you.
inline constexpr int WINDOW = 8;
/// Stage height in case heights: the case plus room for its reflection.
inline constexpr double STAGE_CASES = 1.55;
inline constexpr double CAPTION_HEIGHT = 110;
inline constexpr double CAPTION_MAX_WIDTH = 520;
/// The facing case is never taller than this.
inline constexpr double MAX_CASE_HEIGHT = 460;
/// Cases fade out over this much of the stage's left and right edges (at most a sixth of its width).
inline constexpr double EDGE_FADE = 64;
/// Critically damped: a new target mid-glide keeps the current speed, so nothing stutters or bounces.
inline constexpr SpringSpec GLIDE{1.0, 340};
/// A touchpad's small scrolls follow the fingers, then settle on the nearest case this long after the last one.
inline constexpr int WHEEL_SETTLE_MS = 120;
/// How far a press must move sideways before it is a drag rather than a click (the old UI toolkit's touch slop).
inline constexpr double TOUCH_SLOP = 18;
/// Drag speed is judged on the pointer's last 100 ms; a pointer that stood still for 40 ms has stopped.
inline constexpr qint64 VELOCITY_HORIZON_MS = 100;
inline constexpr qint64 VELOCITY_STOPPED_MS = 40;

/// Where the stage and caption go in a `box` (the shelf's space above the player bar): the case is sized to fit
/// the stage, the caption and the width, and the stage and caption are centred as one group.
struct Layout {
    float unit = 1;
    double stageTop = 0;
    double stageHeight = 0;
    double captionTop = 0;
};
Layout layout(QSizeF box);

/// How wide the stage's edge fades are for a stage `width` wide.
double edgeFor(double width);
/// the old app's roundToInt: halves round up, also below zero (-1.5 → -1).
int roundHalfUp(double v);
/// The album facing you at shelf position `position`.
int centreOf(double position, int count);
/// The albums drawn around `position`, farthest first so the facing case lands on top.
std::vector<int> drawOrder(double position, int count);

/// One pointer sample of a drag: when (ms) and where (x, pixels).
struct Sample {
    qint64 ms;
    double x;
};
/// The pointer's speed at release (pixels per second), fitted to the samples of the last 100 ms.
double velocity(const std::vector<Sample>& samples, qint64 releaseMs);
/// Where a drag released at `velocity` lands, from the shelf's current target (the old app's fling).
double flingTarget(double target, double velocity, double dragUnit);

}  // namespace home_shelf

/// Albums as jewel cases on a shelf (port of CdShelf CdShelf): one faces you, the rest turn their spines in on
/// either side, mirrored in the floor and fading out at the stage's sides. Wheel notches step a case each and pile
/// into one glide when spun fast; touchpads and drags follow the fingers and settle on the nearest case. Clicking a
/// side case brings it round; clicking the facing one (or Enter) flies it to its album page. Under the stage, the
/// facing album's name, artist and year, with Play, its heart and its stars. Right click opens the album menu.
class HomeShelf : public QQuickItem {
    Q_OBJECT

public:
    explicit HomeShelf(PageEnv& env, QQuickItem* parent = nullptr);

    /// New albums keep the shelf's place (clamped to the list), as the old app's shelf keeps its position.
    void setAlbums(std::vector<Album> albums);
    const std::vector<Album>& albums() const { return albums_; }
    /// Puts the shelf at `index` at once.
    void jumpTo(int index);

    double position() const { return glide_->value(); }
    double target() const { return target_; }
    int centre() const { return centre_; }

    /// Glides to shelf position `t` (clamped); `step` moves whole cases from where it is heading.
    void goTo(double t);
    void step(int n);
    /// A wheel or touchpad scroll in the old UI toolkit's units: notches, positive towards the next album.
    void scroll(double delta);
    /// A click at `local` (shelf coordinates): the facing case opens, a side case comes round.
    void click(QPointF local);
    /// The facing case flies to its album page, which opens.
    void openCentre();
    /// Left, Right and Enter (AppShell PageKeys); true when handled.
    bool key(int key);

    /// The album whose case is under `local` (shelf coordinates), nearest the middle first, or -1.
    int caseAt(QPointF local) const;
    /// The facing case's box in scene coordinates, where a flight takes off.
    QRectF centreSlot() const;

    cd::CaseStage* stage() const { return stage_; }
    Text* titleText() const { return title_; }
    Text* detailText() const { return detail_; }
    PillButton* playButton() const { return play_; }
    IconButton* heartButton() const { return heart_; }
    player::RatingStars* ratingStars() const { return stars_; }
    /// "centre:3 pos:3.00 cases:9", for the tests and the debug log.
    QString describe() const;

    /// Lays out at once instead of before the next frame (tests).
    void relayout();

signals:
    /// The album facing you changed.
    void centreChanged(int index);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent* event) override;

private:
    /// The one place a shelf case is made from its album, cover included.
    cd::StageCase stageCase(int index, float unit) const;
    cd::ShelfCamera camera() const;
    void moved(double position);
    void placeCases();
    void showCentre();
    void restyleHeart();
    /// Moving the shelf while a case is still flying home ends the flight: the case is simply on the shelf.
    void endReturn();

    PageEnv& env_;
    std::vector<Album> albums_;
    Spring* glide_;
    double target_ = 0;
    int centre_ = -1;
    QTimer wheelSettle_;
    home_shelf::Layout layout_;

    cd::CaseStage* stage_;
    QQuickItem* caption_;
    Text* title_;
    Text* detail_;
    PillButton* play_;
    IconButton* heart_;
    player::RatingStars* stars_;

    // A press on the stage: a click until it moves sideways past the touch slop, then a drag.
    bool pressed_ = false;
    bool dragging_ = false;
    QPointF pressAt_;
    double lastX_ = 0;
    std::vector<home_shelf::Sample> samples_;
};

}  // namespace apollo::ui
