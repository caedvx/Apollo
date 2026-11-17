// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/edge_fade.hpp"

#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>

namespace apollo::ui {

EdgeFade::EdgeFade(Stops stops, QQuickItem* parent) : QQuickItem(parent), stops_(std::move(stops)) {
    setFlag(ItemHasContents);
}

void EdgeFade::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    update();
}

QSGNode* EdgeFade::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGGeometryNode*>(old);
    const int count = static_cast<int>(stops_.size()) * 2;
    if (!node) {
        node = new QSGGeometryNode;
        auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), count);
        geometry->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new QSGVertexColorMaterial);
        node->setFlag(QSGNode::OwnsMaterial);
    }
    // Two vertices per stop, left and right, so the strip is a stack of horizontal bands. The material wants
    // premultiplied colour.
    auto* v = node->geometry()->vertexDataAsColoredPoint2D();
    const float w = static_cast<float>(width());
    for (std::size_t i = 0; i < stops_.size(); ++i) {
        const auto& [at, c] = stops_[i];
        const float y = static_cast<float>(at * height());
        const float a = c.alphaF();
        const auto r = static_cast<uchar>(c.red() * a);
        const auto g = static_cast<uchar>(c.green() * a);
        const auto b = static_cast<uchar>(c.blue() * a);
        const auto alpha = static_cast<uchar>(c.alpha());
        v[2 * i].set(0, y, r, g, b, alpha);
        v[2 * i + 1].set(w, y, r, g, b, alpha);
    }
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

}  // namespace apollo::ui
