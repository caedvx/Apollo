// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QImage>
#include <QQuickItem>

namespace apollo::ui {

/// A picture cropped to fill a rounded rectangle (shaders/cover.frag), over a flat placeholder fill it can fade in
/// from. Without an image only the fill is drawn.
class RoundedImage : public QQuickItem {
    Q_OBJECT

public:
    explicit RoundedImage(QQuickItem* parent = nullptr);

    void setImage(const QImage& image);
    bool hasImage() const { return !image_.isNull(); }
    void setRadius(double radius);
    void setFill(const QColor& fill);
    /// 0 = only the fill, 1 = only the image.
    void setReveal(double reveal);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    QImage image_;
    bool imageChanged_ = false;
    QColor fill_ = Qt::transparent;
    double radius_ = 0;
    double reveal_ = 1;
};

}  // namespace apollo::ui
