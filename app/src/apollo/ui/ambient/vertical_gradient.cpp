// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/ambient/vertical_gradient.hpp"

#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <algorithm>

#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

VerticalGradient::VerticalGradient(QGradientStops stops, QQuickItem* parent) : QQuickItem(parent), stops_(std::move(stops)) {
    setFlag(ItemHasContents);
}

void VerticalGradient::setStops(QGradientStops stops) {
    stops_ = std::move(stops);
    update();
}

void VerticalGradient::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    update();
}

QSGNode* VerticalGradient::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    if (stops_.isEmpty() || width() <= 0 || height() <= 0) {
        delete old;
        return nullptr;
    }
    // the old UI toolkit holds the first and last colours beyond the ends, so make sure there are stops at 0 and 1.
    QGradientStops stops = stops_;
    std::ranges::sort(stops, {}, &QGradientStop::first);
    if (stops.front().first > 0) stops.prepend({0, stops.front().second});
    if (stops.back().first < 1) stops.append({1, stops.back().second});

    auto* node = static_cast<QSGGeometryNode*>(old);
    if (!node) {
        node = new QSGGeometryNode;
        node->setMaterial(new QSGVertexColorMaterial);
        node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
    }
    // A strip of two vertices per stop; the GPU interpolates the colour between them.
    auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), static_cast<int>(stops.size() * 2));
    geometry->setDrawingMode(QSGGeometry::DrawTriangleStrip);
    QSGGeometry::ColoredPoint2D* v = geometry->vertexDataAsColoredPoint2D();
    const auto w = static_cast<float>(width());
    for (qsizetype i = 0; i < stops.size(); ++i) {
        const auto y = static_cast<float>(stops[i].first * height());
        const QColor c = stops[i].second;
        // The vertex colour material wants premultiplied colour.
        const auto a = static_cast<float>(c.alphaF());
        auto byte = [a](float x) { return static_cast<uchar>(std::lround(x * a * 255)); };
        const uchar r = byte(c.redF()), g = byte(c.greenF()), b = byte(c.blueF()), al = static_cast<uchar>(c.alpha());
        v[2 * i].set(0, y, r, g, b, al);
        v[2 * i + 1].set(w, y, r, g, b, al);
    }
    node->setGeometry(geometry);
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

QGradientStops fadeToGround(double from) {
    return {{from, Qt::transparent}, {1, colors::Bg}};
}

}  // namespace apollo::ui
