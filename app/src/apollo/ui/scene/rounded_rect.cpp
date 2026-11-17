// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/rounded_rect.hpp"

#include <QSGGeometryNode>

#include "apollo/ui/scene/quad.hpp"
#include "apollo/ui/scene/rounded_material.hpp"

namespace apollo::ui {

RoundedRect::RoundedRect(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

void RoundedRect::setColor(const QColor& color) {
    color_ = color;
    update();
}

void RoundedRect::setRadius(double radius) {
    radius_ = radius;
    update();
}

void RoundedRect::setBorder(const QColor& color, double width) {
    borderColor_ = color;
    borderWidth_ = width;
    update();
}

QSGNode* RoundedRect::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGGeometryNode*>(old);
    if (!node) {
        node = new QSGGeometryNode;
        node->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4));
        node->geometry()->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        node->setMaterial(new RoundedMaterial);
        node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
    }
    // One pixel past the edge so the smoothed rim isn't cut off.
    setQuad(*node->geometry(), QRectF(-1, -1, width() + 2, height() + 2), QPointF(0, 0));
    auto& v = static_cast<RoundedMaterial*>(node->material())->values;
    v.size[0] = static_cast<float>(width());
    v.size[1] = static_cast<float>(height());
    v.radius = static_cast<float>(radius_);
    v.borderWidth = static_cast<float>(borderWidth_);
    setPremultiplied(color_, v.fill);
    setPremultiplied(borderColor_, v.border);
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return node;
}

}  // namespace apollo::ui
