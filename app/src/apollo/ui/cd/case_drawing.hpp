// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QImage>
#include <QSGNode>
#include <QString>
#include <map>
#include <memory>
#include <vector>

#include "apollo/ui/cd/case_geometry.hpp"
#include "apollo/ui/cd/case_material.hpp"

class QQuickWindow;
class QSGTransformNode;

namespace apollo::ui::cd {

/// A disc lying in an open tray, turned `angleDeg`.
struct TrayDisc {
    bool shown = false;
    double angleDeg = 0;
};

/// The scene-graph nodes of one jewel case (render thread only). Each face is a transform node holding the face's
/// projective map (rectToQuad) with the face's paint under it, so the face is drawn flat in its own space and the
/// GPU puts it in perspective. Faces are kept between frames and only re-linked when the visible set changes.
/// Three separate parts, so a shelf can stack every reflection, then every shadow, then every case.
class CaseDrawing {
public:
    CaseDrawing();
    ~CaseDrawing();
    CaseDrawing(const CaseDrawing&) = delete;
    CaseDrawing& operator=(const CaseDrawing&) = delete;

    void setCover(QQuickWindow* window, const QImage& cover);
    /// Fades everything drawn out over the left and right `edge` pixels of a stage `width` wide (0: no fade). Set
    /// before the sync calls.
    void setStageFade(float width, float edge);
    /// The case itself; `spine` is the "ARTIST · ALBUM" print (empty: plain spines).
    void syncBody(QQuickWindow* window, const ShelfCamera& camera, const CasePose& pose, const QString& spine,
                  TrayDisc disc);
    /// The front mirrored in the floor; false when the front faces away (nothing to draw).
    bool syncReflection(const ShelfCamera& camera, const CasePose& pose);
    /// A soft contact shadow on the floor under the case.
    void syncShadow(const ShelfCamera& camera, const CasePose& pose);

    QSGNode* body() { return body_.get(); }
    QSGNode* reflection();
    QSGNode* shadow();

private:
    struct Slot;
    Slot& slot(QQuickWindow* window, const Face& face, bool open, size_t index);
    void syncPrint(Slot& slot, const Face& face, const QString& spine, float unit);
    /// Gives a node the stage fade, with `map` taking its drawing space to item coordinates.
    void applyFade(PaintNode& node, const QTransform& map) const;

    CoverTexture cover_;
    float stageWidth_ = 0;
    float stageEdge_ = 0;
    std::unique_ptr<QSGNode> body_;
    std::vector<std::unique_ptr<Slot>> shut_;
    std::vector<std::unique_ptr<Slot>> open_;
    std::vector<QSGNode*> linked_;
    std::unique_ptr<QSGTransformNode> reflection_;
    PaintNode* reflectionPaint_ = nullptr;
    std::unique_ptr<PaintNode> shadow_;
};

/// The paint node root for items that draw cases: the floor reflections, then the floor shadows, then the cases,
/// each drawn in the order they were added this frame. Drawings are kept by key between frames; any not used in a
/// frame are dropped at finish().
class CaseRoot : public QSGNode {
public:
    CaseRoot();
    ~CaseRoot() override;

    /// The drawing for `key`, made on first use.
    CaseDrawing& drawing(const QString& key);
    void begin();
    void addReflection(CaseDrawing& drawing) { pending_[0].push_back(drawing.reflection()); }
    void addShadow(CaseDrawing& drawing) { pending_[1].push_back(drawing.shadow()); }
    void addBody(CaseDrawing& drawing) { pending_[2].push_back(drawing.body()); }
    void finish();

private:
    QSGNode groups_[3];
    std::vector<QSGNode*> linked_[3];
    std::vector<QSGNode*> pending_[3];
    std::map<QString, std::unique_ptr<CaseDrawing>> drawings_;
    std::vector<QString> used_;
};

}  // namespace apollo::ui::cd
