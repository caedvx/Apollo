// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/icon.hpp"

#include <QImage>
#include <QPainter>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSvgRenderer>
#include <cmath>

namespace apollo::ui {

Icon::Icon(const QString& name, const QColor& color, double size, QQuickItem* parent)
    : QQuickItem(parent), name_(name), color_(color) {
    setFlag(ItemHasContents);
    setSize(QSizeF(size, size));
}

void Icon::setName(const QString& name) {
    name_ = name;
    changed_ = true;
    update();
}

void Icon::setColor(const QColor& color) {
    color_ = color;
    changed_ = true;
    update();
}

void Icon::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) {
        changed_ = true;
        update();
    }
}

QSGNode* Icon::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGImageNode*>(old);
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        changed_ = true;
    }
    if (changed_) {
        const double ratio = window()->effectiveDevicePixelRatio();
        QImage image(static_cast<int>(std::ceil(width() * ratio)), static_cast<int>(std::ceil(height() * ratio)),
                     QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        QSvgRenderer(QStringLiteral(":/icons/%1.svg").arg(name_)).render(&painter);
        // Material icons are black shapes; paint the colour through them.
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(image.rect(), color_);
        painter.end();
        node->setTexture(window()->createTextureFromImage(image));
        changed_ = false;
    }
    node->setRect(boundingRect());
    return node;
}

}  // namespace apollo::ui
