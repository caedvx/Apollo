// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointF>
#include <QRectF>
#include <QTransform>
#include <QVector3D>
#include <array>
#include <span>

// The jewel case as a small 3D model and one pinhole camera (port of JewelCase3d). Pure maths: no items, no
// nodes, so the tests can check every number without a window.
namespace apollo::ui::cd {

// A real jewel case, in millimetres: lid over a tray, booklet under the lid, hinge on the left.
inline constexpr float CASE_W = 142;
inline constexpr float CASE_H = 125;
inline constexpr float CASE_D = 10.4f;
inline constexpr float LID_D = 2.2f;
inline constexpr float HINGE_W = 8;
inline constexpr float BOOKLET = 120;
inline constexpr float BOOKLET_X = 15;
inline constexpr float TILT_DEG = 62;

/// Where one case sits, in screen pixels around the camera centre; `lidOpen` runs 0 (shut) to 1 (lid flat to the
/// left). `angle` is the turn about the vertical axis in radians; `dim` darkens cases far from the middle.
struct CasePose {
    float angle = 0;
    float tx = 0;
    float tz = 0;
    float dim = 0;
    float lidOpen = 0;

    /// A case on the shelf at offset `d` (in cases, fractional while gliding) from the one facing you.
    static CasePose shelf(float d, float unit);
    /// A lone case at the camera centre, turned `yawDeg`.
    static CasePose single(float yawDeg, float lidOpen = 0, float tx = 0);
};

enum class FaceKind { Front, LeftSpine, RightSpine, Top, Bottom, TrayFront, LidInside, LidEdge };

/// Which piece a face belongs to: the shut case is one box; open, the lid swings away from the tray.
enum class Part { Whole, Lid, Tray };

/// One flat side. Corners run top-left, top-right, bottom-right, bottom-left as seen from outside the face; `w` and
/// `h` are its size in millimetres, which is also the size of the face's own drawing space (times the unit).
struct Face {
    FaceKind kind;
    std::array<QVector3D, 4> corners;
    QVector3D normal;
    float w;
    float h;
    Part part = Part::Whole;
};

/// The shut case: one box, drawn in this order.
std::span<const Face> shutFaces();
/// The open case: tray first, then the lid over it, so a half-open lid stays in front.
std::span<const Face> openFaces();
/// Which list a pose uses.
std::span<const Face> facesFor(const CasePose& pose);

using Quad = std::array<QPointF, 4>;

/// One camera for a whole shelf, so every case and every face shares the same perspective.
class ShelfCamera {
public:
    ShelfCamera(QPointF centre, float unit);
    /// The shelf's camera: centred across the stage, the case's middle a little above the stage's middle.
    static ShelfCamera forStage(double stageWidth, float unit);

    QPointF centre() const { return centre_; }
    float unit() const { return unit_; }
    /// Where the floor is, below the camera centre, in pixels.
    float floorY() const { return floorY_; }

    /// A face's corners on screen.
    Quad quad(const Face& face, const CasePose& pose) const;
    /// Any four model points on screen; `mirror` reflects them in the floor.
    Quad quad(const std::array<QVector3D, 4>& corners, const CasePose& pose, bool mirror) const;
    /// Whether the face looks toward the camera (back faces are skipped).
    bool facing(const Face& face, const CasePose& pose) const;
    /// How lit a face is, 0.55 (away from the light) to 1.
    float light(const Face& face, const CasePose& pose) const;

    /// Whether `p` lands on the case, judged on its visible faces.
    bool hits(QPointF p, const CasePose& pose) const;
    /// Screen bounds of everything drawn for the case.
    QRectF bounds(const CasePose& pose) const;

private:
    QVector3D world(QVector3D p, const CasePose& pose, bool mirror, Part part) const;
    QPointF project(QVector3D w) const;
    QVector3D rotateNormal(const Face& face, const CasePose& pose) const;

    QPointF centre_;
    float unit_;
    float focal_;
    float floorY_;
};

/// The projective map taking a w×h rectangle onto `q` (top-left, top-right, bottom-right, bottom-left). QTransform
/// holds the full 3×3 matrix, so a face drawn in its own w×h space lands on screen in true perspective.
QTransform rectToQuad(float w, float h, const Quad& q);

bool insideQuad(QPointF p, const Quad& q);

/// The darkening laid over a face: 1 − light × (1 − dim).
float shadeFor(const ShelfCamera& camera, const Face& face, const CasePose& pose);

/// The glare's centre along the lid's diagonal (0..1) for a case turned `angle` radians.
float glareCentre(float angle);

/// How much of a shelf shows at item x `x` on a stage `width` wide whose sides fade out over `edge` pixels: 0 at
/// either side, 1 from `edge` in (CdShelf's DstIn gradient). An `edge` of 0 means no fade.
float edgeFade(double x, double width, double edge);

/// Pixels per millimetre for a case filling a `size` box; `fitOpen` leaves room for the lid lying open beside it.
float fitUnit(QSizeF size, bool fitOpen);

}  // namespace apollo::ui::cd
