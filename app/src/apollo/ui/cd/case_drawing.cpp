// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/cd/case_drawing.hpp"

#include <QFontMetricsF>
#include <QMatrix4x4>
#include <QQuickWindow>
#include <QSGOpacityNode>
#include <QSGTextNode>
#include <QSGTransformNode>
#include <QTextLayout>
#include <algorithm>
#include <cmath>
#include <numbers>

#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui::cd {

namespace {

/// How far each quad reaches past its face (face pixels) so the shader can smooth the edge.
constexpr double EDGE = 2;

Paint paintFor(FaceKind kind) {
    switch (kind) {
    case FaceKind::Front: return Paint::Front;
    case FaceKind::LeftSpine:
    case FaceKind::RightSpine: return Paint::SpineBase;
    case FaceKind::Top:
    case FaceKind::Bottom: return Paint::Edge;
    case FaceKind::TrayFront: return Paint::Tray;
    case FaceKind::LidInside: return Paint::LidInside;
    case FaceKind::LidEdge: return Paint::LidEdge;
    }
    return Paint::None;
}

const Face& shutFront() { return shutFaces().back(); }

/// The spine's print: the detail face at 3.6 mm, spaced 0.08 em, white at 0.78 (JewelCaseView spineText).
QFont spineFont(float unit) {
    QFont font = type::detail();
    const double px = 3.6 * unit;
    font.setPointSizeF(px * 0.75);
    font.setLetterSpacing(QFont::AbsoluteSpacing, 0.08 * px);
    return font;
}

}  // namespace

/// One face's nodes. The root is a transform node not owned by its parent (the drawing relinks it); everything under
/// it is owned by it.
struct CaseDrawing::Slot {
    std::unique_ptr<QSGTransformNode> root;
    PaintNode* base = nullptr;
    // Spines: the print, then the plastic over it. The print fades as a whole with the stage's edges.
    QSGOpacityNode* printFade = nullptr;
    QSGTransformNode* printAt = nullptr;
    QSGTextNode* print = nullptr;
    PaintNode* over = nullptr;
    QString printed;
    float printedUnit = 0;
    // The tray: its disc.
    QSGTransformNode* discAt = nullptr;
    PaintNode* discBase = nullptr;
    PaintNode* discOver = nullptr;
    PaintNode* shade = nullptr;
};

CaseDrawing::CaseDrawing() : body_(std::make_unique<QSGNode>()) {
    body_->setFlag(QSGNode::OwnedByParent, false);
    shut_.resize(shutFaces().size());
    open_.resize(openFaces().size());
}

CaseDrawing::~CaseDrawing() {
    // Unlink first: the slots' roots and the parts aren't owned by the nodes they hang under.
    body_->removeAllChildNodes();
    if (QSGNode* parent = body_->parent()) parent->removeChildNode(body_.get());
    if (reflection_ && reflection_->parent()) reflection_->parent()->removeChildNode(reflection_.get());
    if (shadow_ && shadow_->parent()) shadow_->parent()->removeChildNode(shadow_.get());
}

void CaseDrawing::setCover(QQuickWindow* window, const QImage& cover) { cover_.update(window, cover); }

void CaseDrawing::setStageFade(float width, float edge) {
    stageWidth_ = width;
    stageEdge_ = edge;
}

void CaseDrawing::applyFade(PaintNode& node, const QTransform& map) const {
    auto& v = node.values();
    v.stageFade[0] = stageWidth_;
    v.stageFade[1] = stageEdge_;
    // The shader turns a point p of the node's space into item x as (x row · (p, 1)) / (w row · (p, 1)).
    v.fadeX[0] = static_cast<float>(map.m11());
    v.fadeX[1] = static_cast<float>(map.m21());
    v.fadeX[2] = static_cast<float>(map.m31());
    v.fadeW[0] = static_cast<float>(map.m13());
    v.fadeW[1] = static_cast<float>(map.m23());
    v.fadeW[2] = static_cast<float>(map.m33());
}

CaseDrawing::Slot& CaseDrawing::slot(QQuickWindow* window, const Face& face, bool open, size_t index) {
    std::unique_ptr<Slot>& made = open ? open_[index] : shut_[index];
    if (made) return *made;
    made = std::make_unique<Slot>();
    Slot& s = *made;
    s.root = std::make_unique<QSGTransformNode>();
    s.root->setFlag(QSGNode::OwnedByParent, false);
    s.base = new PaintNode(paintFor(face.kind));
    s.root->appendChildNode(s.base);
    if (face.kind == FaceKind::LeftSpine || face.kind == FaceKind::RightSpine) {
        s.printAt = new QSGTransformNode;
        s.print = window->createTextNode();
        s.print->setRenderType(QSGTextNode::QtRendering);
        s.printAt->appendChildNode(s.print);
        s.printFade = new QSGOpacityNode;
        s.printFade->appendChildNode(s.printAt);
        s.root->appendChildNode(s.printFade);
        s.over = new PaintNode(Paint::SpineOver);
        s.root->appendChildNode(s.over);
    }
    if (face.kind == FaceKind::TrayFront) {
        s.discAt = new QSGTransformNode;
        s.discBase = new PaintNode(Paint::DiscBase);
        s.discOver = new PaintNode(Paint::DiscOver);
        s.discAt->appendChildNode(s.discBase);
        s.discAt->appendChildNode(s.discOver);
        s.root->appendChildNode(s.discAt);
    }
    s.shade = new PaintNode(Paint::Shade);
    s.root->appendChildNode(s.shade);
    return s;
}

void CaseDrawing::syncPrint(Slot& s, const Face& face, const QString& spine, float unit) {
    // Spine print only where it can be read (rememberCaseArt: none below 1 px per mm).
    const QString label = unit < 1 ? QString() : spine;
    if (label != s.printed || unit != s.printedUnit) {
        s.printed = label;
        s.printedUnit = unit;
        s.print->clear();
        if (!label.isEmpty()) {
            const QFont font = spineFont(unit);
            const QString text = QFontMetricsF(font).elidedText(label, Qt::ElideRight, CASE_H * unit * 0.9);
            QTextLayout layout(text, font);
            layout.beginLayout();
            QTextLine line = layout.createLine();
            line.setLineWidth(1e6);
            layout.endLayout();
            s.print->setColor(colors::white(0.78));
            s.print->addTextLayout(QPointF(0, 0), &layout);
            // Read top to bottom, as spines are: turned a quarter clockwise, centred on the face.
            const double tw = line.naturalTextWidth();
            const double th = line.height();
            QMatrix4x4 m;
            m.translate(static_cast<float>(face.w * unit / 2 + th / 2), static_cast<float>((face.h * unit - tw) / 2));
            m.rotate(90, 0, 0, 1);
            s.printAt->setMatrix(m);
        }
    }
}

void CaseDrawing::syncBody(QQuickWindow* window, const ShelfCamera& camera, const CasePose& pose, const QString& spine,
                           TrayDisc disc) {
    const float u = camera.unit();
    const bool open = pose.lidOpen > 0;
    const std::span<const Face> faces = facesFor(pose);
    std::vector<QSGNode*> wanted;
    for (size_t i = 0; i < faces.size(); ++i) {
        const Face& face = faces[i];
        if (!camera.facing(face, pose)) continue;
        Slot& s = slot(window, face, open, i);
        const QSizeF size(face.w * u, face.h * u);
        const QTransform map =
            rectToQuad(static_cast<float>(size.width()), static_cast<float>(size.height()), camera.quad(face, pose));
        s.root->setMatrix(QMatrix4x4(map));
        auto prepare = [&](PaintNode* node, QSizeF area, const QTransform& toItem) {
            node->setArea(area, EDGE);
            node->values().unit = u;
            // Every node binds a texture (the shader samples one); only cover parts read it.
            cover_.apply(*node);
            applyFade(*node, toItem);
            node->markDirty(QSGNode::DirtyMaterial);
        };
        prepare(s.base, size, map);
        auto& v = s.base->values();
        switch (face.kind) {
        case FaceKind::Front:
            v.params[0] = pose.angle;
            v.params[1] = glareCentre(pose.angle);
            break;
        case FaceKind::LidInside: break;
        case FaceKind::LeftSpine:
        case FaceKind::RightSpine:
            prepare(s.over, size, map);
            // The shut case's left spine carries the lid along its right edge; open, it is the tray's own spine.
            s.over->values().params[0] = face.kind == FaceKind::LeftSpine && face.part == Part::Whole ? 1 : 0;
            syncPrint(s, face, spine, u);
            // The print is a text node, not drawn by the shader: it fades by its spine's middle.
            s.printFade->setOpacity(edgeFade(map.map(QPointF(size.width() / 2, size.height() / 2)).x(), stageWidth_,
                                             stageEdge_));
            break;
        case FaceKind::Top:
        case FaceKind::Bottom: v.params[0] = face.kind == FaceKind::Top && face.part == Part::Whole ? 1 : 0; break;
        case FaceKind::TrayFront: {
            v.params[0] = disc.shown ? 1 : 0;
            const float r = 59 * u;
            QMatrix4x4 at;
            at.translate(static_cast<float>(size.width() / 2 + 2 * u - r), static_cast<float>(size.height() / 2 - r));
            s.discAt->setMatrix(at);
            const QTransform discMap = QTransform::fromTranslate(at(0, 3), at(1, 3)) * map;
            for (PaintNode* d : {s.discBase, s.discOver}) prepare(d, QSizeF(2 * r, 2 * r), discMap);
            s.discBase->setPaint(disc.shown ? Paint::DiscBase : Paint::None);
            s.discOver->setPaint(disc.shown ? Paint::DiscOver : Paint::None);
            s.discBase->values().params[0] = static_cast<float>(disc.angleDeg * std::numbers::pi / 180);
            break;
        }
        case FaceKind::LidEdge: break;
        }
        prepare(s.shade, size, map);
        s.shade->values().params[0] = shadeFor(camera, face, pose);
        wanted.push_back(s.root.get());
    }
    if (wanted != linked_) {
        body_->removeAllChildNodes();
        for (QSGNode* node : wanted) body_->appendChildNode(node);
        linked_ = std::move(wanted);
    }
}

QSGNode* CaseDrawing::reflection() {
    if (!reflection_) {
        reflection_ = std::make_unique<QSGTransformNode>();
        reflection_->setFlag(QSGNode::OwnedByParent, false);
        reflectionPaint_ = new PaintNode(Paint::Reflection);
        reflection_->appendChildNode(reflectionPaint_);
    }
    return reflection_.get();
}

QSGNode* CaseDrawing::shadow() {
    if (!shadow_) {
        shadow_ = std::make_unique<PaintNode>(Paint::FloorShadow);
        shadow_->setFlag(QSGNode::OwnedByParent, false);
    }
    return shadow_.get();
}

bool CaseDrawing::syncReflection(const ShelfCamera& camera, const CasePose& pose) {
    const Face& front = shutFront();
    if (!camera.facing(front, pose)) return false;
    reflection();
    const float u = camera.unit();
    const QSizeF size(front.w * u, front.h * u);
    const QTransform map = rectToQuad(static_cast<float>(size.width()), static_cast<float>(size.height()),
                                      camera.quad(front.corners, pose, true));
    reflection_->setMatrix(QMatrix4x4(map));
    PaintNode& paint = *reflectionPaint_;
    paint.setArea(size, EDGE);
    auto& v = paint.values();
    v.unit = u;
    v.params[0] = pose.angle;
    v.params[1] = glareCentre(pose.angle);
    v.params[2] = pose.dim;
    cover_.apply(paint);
    applyFade(paint, map);
    // The fade runs down the floor in item pixels; the shader maps its face point back there with the y and w rows.
    const float top = static_cast<float>(camera.centre().y()) + camera.floorY() * 0.78f;
    const float length = CASE_H * u * 0.42f;
    const float y[4] = {static_cast<float>(map.m12()), static_cast<float>(map.m22()), static_cast<float>(map.m32()), top};
    const float w[4] = {static_cast<float>(map.m13()), static_cast<float>(map.m23()), static_cast<float>(map.m33()), length};
    std::copy(std::begin(y), std::end(y), v.fadeY);
    std::copy(std::begin(w), std::end(w), v.fadeW);
    paint.markDirty(QSGNode::DirtyMaterial);
    return true;
}

void CaseDrawing::syncShadow(const ShelfCamera& camera, const CasePose& pose) {
    shadow();
    const Quad q = camera.quad(shutFront().corners, pose, false);
    const double left = std::min(q[3].x(), q[2].x());
    const double right = std::max(q[3].x(), q[2].x());
    const double y = (q[2].y() + q[3].y()) / 2;
    const double cx = (left + right) / 2;
    const double r = (right - left) * 0.62;
    shadow_->setArea(QSizeF(2 * r, 0.18 * r), 1, QPointF(cx - r, y - 0.09 * r));
    cover_.apply(*shadow_);
    // Drawn in item coordinates already.
    applyFade(*shadow_, QTransform());
    auto& v = shadow_->values();
    v.params[0] = static_cast<float>(cx);
    v.params[1] = static_cast<float>(y);
    v.params[2] = static_cast<float>(r);
    v.params[3] = 0.55f * (1 - pose.dim);
    shadow_->markDirty(QSGNode::DirtyMaterial);
}

CaseRoot::CaseRoot() {
    for (QSGNode& group : groups_) {
        group.setFlag(QSGNode::OwnedByParent, false);
        appendChildNode(&group);
    }
}

CaseRoot::~CaseRoot() {
    for (QSGNode& group : groups_) group.removeAllChildNodes();
    removeAllChildNodes();
}

CaseDrawing& CaseRoot::drawing(const QString& key) {
    used_.push_back(key);
    std::unique_ptr<CaseDrawing>& d = drawings_[key];
    if (!d) d = std::make_unique<CaseDrawing>();
    return *d;
}

void CaseRoot::begin() {
    for (auto& list : pending_) list.clear();
    used_.clear();
}

void CaseRoot::finish() {
    for (size_t g = 0; g < 3; ++g) {
        if (pending_[g] == linked_[g]) continue;
        groups_[g].removeAllChildNodes();
        for (QSGNode* node : pending_[g]) groups_[g].appendChildNode(node);
        linked_[g] = pending_[g];
    }
    std::erase_if(drawings_, [&](const auto& entry) { return std::ranges::find(used_, entry.first) == used_.end(); });
}

}  // namespace apollo::ui::cd
