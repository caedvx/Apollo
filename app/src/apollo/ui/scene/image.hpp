// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QImage>
#include <QQuickItem>

namespace apollo::ui {

/// A picture that fills the item, cropped to keep its aspect (like a cover in a square slot).
class Image : public QQuickItem {
    Q_OBJECT

public:
    explicit Image(QQuickItem* parent = nullptr);
    void setImage(const QImage& image);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    QImage image_;
    bool changed_ = false;
};

}  // namespace apollo::ui
