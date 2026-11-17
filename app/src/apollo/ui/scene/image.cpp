// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/image.hpp"

#include <QQuickWindow>
#include <QSGImageNode>

namespace apollo::ui {

Image::Image(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

void Image::setImage(const QImage& image) {
    image_ = image;
    changed_ = true;
    update();
}

QSGNode* Image::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    if (image_.isNull()) {
        delete old;
        return nullptr;
    }
    auto* node = static_cast<QSGImageNode*>(old);
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        changed_ = true;
    }
    if (changed_) {
        node->setTexture(window()->createTextureFromImage(image_));
        changed_ = false;
    }
    // Crop the source to the item's aspect, centred.
    const QSizeF source = image_.size();
    const double scale = std::max(width() / source.width(), height() / source.height());
    const QSizeF shown(width() / scale, height() / scale);
    node->setSourceRect(QRectF(QPointF((source.width() - shown.width()) / 2, (source.height() - shown.height()) / 2), shown));
    node->setRect(boundingRect());
    return node;
}

}  // namespace apollo::ui
