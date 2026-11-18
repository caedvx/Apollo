// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QHash>
#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QString>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/cd/case_geometry.hpp"

namespace apollo::ui {

class Spring;
struct UiContext;

namespace cd {

class CoverSource;
class DiscSpin;

/// "ARTIST  ·  ALBUM" in capitals, as printed along a spine.
QString spineLabel(const Album& album);

/// One jewel case in real perspective, filling its box with its own camera (port of JewelCaseView + JewelCase3d):
/// the booklet (the cover) under a clear lid with hinge ribs, tabs, lip and a glare that slides as the case turns;
/// spines with the "ARTIST · ALBUM" print; open, the lid swings about the hinge to lie flat on the left, showing the
/// booklet inside it and the tray with its disc. Faces are lit from the upper left. The case fills its box exactly
/// (height 125 : width 142, or 284 with fitOpen) so it lines up with what sits beside it; a turned case or a lid in
/// mid-swing overhangs a little.
///
///     auto* box = new cd::JewelCase(ui, parent);
///     box->setAlbum(album);
///     box->setYaw(14);              // degrees; spines show by default once turned
///     box->setFitOpen(true);        // sized for the open case: shut, it sits in the right half
///     box->lidTo(1);                // swing the lid open (settle spring); setLidOpen(t) jumps
///     box->setTrayDisc(true);       // the disc lies in the tray...
///     box->setDiscSpin(spin);       // ...turning with this spin
class JewelCase : public QQuickItem {
    Q_OBJECT

public:
    enum class Spine { Auto, Shown, Hidden };

    explicit JewelCase(UiContext& ui, QQuickItem* parent = nullptr);

    /// Cover and spine print from the album.
    void setAlbum(const Album& album);
    void setCover(const QString& coverArt);
    const QString& cover() const { return coverArt_; }
    void setSpineLabel(const QString& label);
    /// Turn about the vertical axis, degrees; positive brings the right edge toward you.
    void setYaw(double degrees);
    double yaw() const { return yaw_; }
    /// 0 shut … 1 lid lying flat to the left. Jumps (stopping lidTo).
    void setLidOpen(double open);
    double lidOpen() const { return lid_; }
    /// Moves the lid with the settle spring (ApolloMotion.settle), keeping its speed if already moving.
    void lidTo(double target);
    /// Lays the case out for the lid lying open beside the tray, so opening it doesn't resize it.
    void setFitOpen(bool fitOpen);
    /// Auto prints the spines when the case is turned or laid out open (the old app's default).
    void setSpine(Spine spine);
    void setTrayDisc(bool shown);
    bool trayDisc() const { return trayDisc_; }
    /// The tray disc turns with `spin` (nullptr: still).
    void setDiscSpin(DiscSpin* spin);
    double discAngle() const;

    /// The camera and pose the case is drawn with at the current size.
    ShelfCamera camera() const;
    CasePose pose() const;
    /// Whether a point (item coordinates) lands on the visible case.
    bool hits(QPointF local) const;
    /// The whole layout box in scene coordinates, which is what a CaseFlight lands on.
    QRectF sceneBox() const;

signals:
    void lidChanged(double open);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void refreshCover();
    bool spineShown() const;

    CoverSource* covers_;
    QString coverArt_;
    QImage image_;
    QString spine_;
    double yaw_ = 0;
    double lid_ = 0;
    bool fitOpen_ = false;
    Spine spineMode_ = Spine::Auto;
    bool trayDisc_ = false;
    QPointer<DiscSpin> spin_;
    QMetaObject::Connection turning_;
    Spring* lidSpring_;
};

/// One case on a CaseStage. `key` identifies it between frames (the album id).
struct StageCase {
    QString key;
    QString coverArt;
    QString spine;
    CasePose pose;
    /// Drawn on the floor (reflection, shadow) but not itself: it is flying (CaseFlight::hidesOnShelf).
    bool hidden = false;
};

/// Several cases sharing one camera, the way the Home shelf draws them (CdShelf's drawBehind): every reflection
/// in the floor first, then every contact shadow, then the cases, in the order given — pass the farthest first so
/// the case facing you lands on top. The shelf page owns the layout and motion; this draws.
///
///     stage->setCamera(cd::ShelfCamera::forStage(stage->width(), unit));
///     for (int i = first; i <= last; ++i)   // sorted by |i - position|, farthest first
///         cases.push_back({id, cover, spineLabel(album), cd::CasePose::shelf(i - position, unit)});
///     stage->setCases(std::move(cases));
///     int hit = stage->caseAt(click);       // index into those cases, the topmost one
class CaseStage : public QQuickItem {
    Q_OBJECT

public:
    explicit CaseStage(UiContext& ui, QQuickItem* parent = nullptr);

    void setCamera(const ShelfCamera& camera);
    const ShelfCamera& camera() const { return camera_; }
    void setCases(std::vector<StageCase> cases);
    const std::vector<StageCase>& cases() const { return cases_; }
    /// Reflections and shadows on the floor (on by default).
    void setFloor(bool floor);
    /// Fades everything out over the stage's left and right `edge` pixels, as the Home shelf does (0, the default:
    /// no fade).
    void setEdgeFade(double edge);
    double edgeFade() const { return edgeFade_; }
    /// The topmost case under a point (item coordinates) as an index into cases(), or -1.
    int caseAt(QPointF local) const;

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    void refreshCovers();

    CoverSource* covers_;
    ShelfCamera camera_;
    std::vector<StageCase> cases_;
    QHash<QString, QImage> images_;
    bool floor_ = true;
    double edgeFade_ = 0;
};

}  // namespace cd
}  // namespace apollo::ui
