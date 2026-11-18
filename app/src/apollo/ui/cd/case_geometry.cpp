// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/cd/case_geometry.hpp"

#include <QSizeF>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace apollo::ui::cd {

namespace {

constexpr float PI = std::numbers::pi_v<float>;
constexpr float HW = CASE_W / 2;
constexpr float HH = CASE_H / 2;
constexpr float TRAY_D = CASE_D - LID_D;

float sign(float v) { return v > 0 ? 1.0f : (v < 0 ? -1.0f : 0.0f); }

const QVector3D TO_LIGHT = QVector3D(-0.45f, -0.65f, -0.62f).normalized();

/// The lid turns about its hinge, the front-left edge, swinging toward you and over to lie flat on the left.
QVector3D turnLid(QVector3D p, float open, float pivotX) {
    const float t = open * PI;
    const float c = std::cos(t);
    const float s = std::sin(t);
    const float rx = p.x() - pivotX;
    return {rx * c + p.z() * s + pivotX, p.y(), -rx * s + p.z() * c};
}

using V = QVector3D;

const std::array<Face, 5> SHUT{{
    {FaceKind::LeftSpine, {V(-HW, -HH, CASE_D), V(-HW, -HH, 0), V(-HW, HH, 0), V(-HW, HH, CASE_D)}, V(-1, 0, 0), CASE_D, CASE_H},
    {FaceKind::RightSpine, {V(HW, -HH, 0), V(HW, -HH, CASE_D), V(HW, HH, CASE_D), V(HW, HH, 0)}, V(1, 0, 0), CASE_D, CASE_H},
    {FaceKind::Top, {V(-HW, -HH, CASE_D), V(HW, -HH, CASE_D), V(HW, -HH, 0), V(-HW, -HH, 0)}, V(0, -1, 0), CASE_W, CASE_D},
    {FaceKind::Bottom, {V(-HW, HH, 0), V(HW, HH, 0), V(HW, HH, CASE_D), V(-HW, HH, CASE_D)}, V(0, 1, 0), CASE_W, CASE_D},
    {FaceKind::Front, {V(-HW, -HH, 0), V(HW, -HH, 0), V(HW, HH, 0), V(-HW, HH, 0)}, V(0, 0, -1), CASE_W, CASE_H},
}};

const std::array<Face, 10> OPEN{{
    {FaceKind::LeftSpine, {V(-HW, -HH, CASE_D), V(-HW, -HH, LID_D), V(-HW, HH, LID_D), V(-HW, HH, CASE_D)}, V(-1, 0, 0), TRAY_D, CASE_H, Part::Tray},
    {FaceKind::RightSpine, {V(HW, -HH, LID_D), V(HW, -HH, CASE_D), V(HW, HH, CASE_D), V(HW, HH, LID_D)}, V(1, 0, 0), TRAY_D, CASE_H, Part::Tray},
    {FaceKind::Top, {V(-HW, -HH, CASE_D), V(HW, -HH, CASE_D), V(HW, -HH, LID_D), V(-HW, -HH, LID_D)}, V(0, -1, 0), CASE_W, TRAY_D, Part::Tray},
    {FaceKind::Bottom, {V(-HW, HH, LID_D), V(HW, HH, LID_D), V(HW, HH, CASE_D), V(-HW, HH, CASE_D)}, V(0, 1, 0), CASE_W, TRAY_D, Part::Tray},
    {FaceKind::TrayFront, {V(-HW, -HH, LID_D), V(HW, -HH, LID_D), V(HW, HH, LID_D), V(-HW, HH, LID_D)}, V(0, 0, -1), CASE_W, CASE_H, Part::Tray},
    {FaceKind::LidEdge, {V(HW, -HH, 0), V(HW, -HH, LID_D), V(HW, HH, LID_D), V(HW, HH, 0)}, V(1, 0, 0), LID_D, CASE_H, Part::Lid},
    {FaceKind::LidEdge, {V(-HW, -HH, LID_D), V(HW, -HH, LID_D), V(HW, -HH, 0), V(-HW, -HH, 0)}, V(0, -1, 0), CASE_W, LID_D, Part::Lid},
    {FaceKind::LidEdge, {V(-HW, HH, 0), V(HW, HH, 0), V(HW, HH, LID_D), V(-HW, HH, LID_D)}, V(0, 1, 0), CASE_W, LID_D, Part::Lid},
    // Seen from inside, so left and right swap: open flat, the booklet reads the right way round.
    {FaceKind::LidInside, {V(HW, -HH, LID_D), V(-HW, -HH, LID_D), V(-HW, HH, LID_D), V(HW, HH, LID_D)}, V(0, 0, 1), CASE_W, CASE_H, Part::Lid},
    {FaceKind::Front, {V(-HW, -HH, 0), V(HW, -HH, 0), V(HW, HH, 0), V(-HW, HH, 0)}, V(0, 0, -1), CASE_W, CASE_H, Part::Lid},
}};

}  // namespace

CasePose CasePose::shelf(float d, float unit) {
    const float a = std::abs(d);
    const float near = std::min(a, 1.0f);
    return {
        .angle = sign(d) * near * TILT_DEG * PI / 180,
        .tx = sign(d) * (near * 0.64f + (a - near) * 0.19f) * CASE_W * unit,
        .tz = near * 0.62f * CASE_W * unit,
        .dim = std::min(a * 0.11f, 0.7f),
    };
}

CasePose CasePose::single(float yawDeg, float lidOpen, float tx) {
    return {.angle = yawDeg * PI / 180, .tx = tx, .tz = 0, .dim = 0, .lidOpen = lidOpen};
}

std::span<const Face> shutFaces() { return SHUT; }
std::span<const Face> openFaces() { return OPEN; }
std::span<const Face> facesFor(const CasePose& pose) { return pose.lidOpen > 0 ? openFaces() : shutFaces(); }

ShelfCamera::ShelfCamera(QPointF centre, float unit)
    : centre_(centre), unit_(unit), focal_(CASE_W * unit * 3.1f), floorY_((CASE_H / 2 + 1.5f) * unit) {}

ShelfCamera ShelfCamera::forStage(double stageWidth, float unit) {
    return ShelfCamera(QPointF(stageWidth / 2, CASE_H * unit * 0.56f), unit);
}

QVector3D ShelfCamera::world(QVector3D p, const CasePose& pose, bool mirror, Part part) const {
    const QVector3D q = part == Part::Lid ? turnLid(p, pose.lidOpen, -CASE_W / 2) : p;
    const float x = q.x() * unit_;
    const float z = (q.z() - CASE_D / 2) * unit_;
    const float y = mirror ? 2 * floorY_ - q.y() * unit_ : q.y() * unit_;
    const float c = std::cos(pose.angle);
    const float s = std::sin(pose.angle);
    return {x * c + z * s + pose.tx, y, -x * s + z * c + pose.tz};
}

QPointF ShelfCamera::project(QVector3D w) const {
    const float k = focal_ / (focal_ + w.z());
    return {centre_.x() + w.x() * k, centre_.y() + w.y() * k};
}

Quad ShelfCamera::quad(const Face& face, const CasePose& pose) const {
    Quad out;
    for (size_t i = 0; i < 4; ++i) out[i] = project(world(face.corners[i], pose, false, face.part));
    return out;
}

Quad ShelfCamera::quad(const std::array<QVector3D, 4>& corners, const CasePose& pose, bool mirror) const {
    Quad out;
    for (size_t i = 0; i < 4; ++i) out[i] = project(world(corners[i], pose, mirror, Part::Whole));
    return out;
}

QVector3D ShelfCamera::rotateNormal(const Face& face, const CasePose& pose) const {
    const QVector3D n = face.part == Part::Lid ? turnLid(face.normal, pose.lidOpen, 0) : face.normal;
    const float c = std::cos(pose.angle);
    const float s = std::sin(pose.angle);
    return {n.x() * c + n.z() * s, n.y(), -n.x() * s + n.z() * c};
}

bool ShelfCamera::facing(const Face& face, const CasePose& pose) const {
    QVector3D sum;
    for (const QVector3D& corner : face.corners) sum += corner;
    const QVector3D mid = world(sum / 4, pose, false, face.part);
    return QVector3D::dotProduct(rotateNormal(face, pose), mid - QVector3D(0, 0, -focal_)) < 0;
}

float ShelfCamera::light(const Face& face, const CasePose& pose) const {
    const float lambert = std::max(QVector3D::dotProduct(rotateNormal(face, pose), TO_LIGHT), 0.0f);
    return std::min(0.55f + 0.45f * lambert / 0.62f, 1.0f);
}

bool ShelfCamera::hits(QPointF p, const CasePose& pose) const {
    return std::ranges::any_of(facesFor(pose), [&](const Face& f) { return facing(f, pose) && insideQuad(p, quad(f, pose)); });
}

QRectF ShelfCamera::bounds(const CasePose& pose) const {
    double left = 1e9, top = 1e9, right = -1e9, bottom = -1e9;
    for (const Face& face : facesFor(pose)) {
        for (const QPointF& p : quad(face, pose)) {
            left = std::min(left, p.x());
            top = std::min(top, p.y());
            right = std::max(right, p.x());
            bottom = std::max(bottom, p.y());
        }
    }
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

QTransform rectToQuad(float w, float h, const Quad& q) {
    const auto [p0, p1, p2, p3] = q;
    const double sx = p0.x() - p1.x() + p2.x() - p3.x();
    const double sy = p0.y() - p1.y() + p2.y() - p3.y();
    const double dx1 = p1.x() - p2.x(), dx2 = p3.x() - p2.x();
    const double dy1 = p1.y() - p2.y(), dy2 = p3.y() - p2.y();
    const double den = dx1 * dy2 - dx2 * dy1;
    const double g = den == 0 ? 0 : (sx * dy2 - dx2 * sy) / den;
    const double k = den == 0 ? 0 : (dx1 * sy - sx * dy1) / den;
    // QTransform maps x' = m11·x + m21·y + m31, y' = m12·x + m22·y + m32, w = m13·x + m23·y + m33.
    return QTransform((p1.x() - p0.x() + g * p1.x()) / w, (p1.y() - p0.y() + g * p1.y()) / w, g / w,
                      (p3.x() - p0.x() + k * p3.x()) / h, (p3.y() - p0.y() + k * p3.y()) / h, k / h,
                      p0.x(), p0.y(), 1);
}

bool insideQuad(QPointF p, const Quad& q) {
    float side = 0;
    for (size_t i = 0; i < 4; ++i) {
        const QPointF a = q[i];
        const QPointF b = q[(i + 1) % 4];
        const auto cross = static_cast<float>((b.x() - a.x()) * (p.y() - a.y()) - (b.y() - a.y()) * (p.x() - a.x()));
        if (cross == 0) continue;
        if (side == 0) side = sign(cross);
        else if (sign(cross) != side) return false;
    }
    return true;
}

float shadeFor(const ShelfCamera& camera, const Face& face, const CasePose& pose) {
    return 1 - camera.light(face, pose) * (1 - pose.dim);
}

float glareCentre(float angle) {
    const float turn = std::clamp(angle / (TILT_DEG * PI / 180), -1.0f, 1.0f);
    return 0.36f - turn * 0.3f;
}

float edgeFade(double x, double width, double edge) {
    if (edge <= 0) return 1;
    return static_cast<float>(std::clamp(x / edge, 0.0, 1.0) * std::clamp((width - x) / edge, 0.0, 1.0));
}

float fitUnit(QSizeF size, bool fitOpen) {
    return static_cast<float>(std::min(size.height() / CASE_H, size.width() / (CASE_W * (fitOpen ? 2.0 : 1.0))));
}

}  // namespace apollo::ui::cd
