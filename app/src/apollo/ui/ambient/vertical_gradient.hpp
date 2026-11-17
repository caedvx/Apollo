// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QGradientStops>
#include <QQuickItem>

namespace apollo::ui {

/// A top-to-bottom colour gradient filling the item (the old UI toolkit's Brush.verticalGradient): scroll-edge shades under the
/// chrome, and fadeToGround over an ambient cover.
class VerticalGradient : public QQuickItem {
    Q_OBJECT

public:
    explicit VerticalGradient(QGradientStops stops = {}, QQuickItem* parent = nullptr);
    void setStops(QGradientStops stops);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    QGradientStops stops_;
};

/// Clear from `from` down to the page ground at the bottom (Ambient fadeToGround).
QGradientStops fadeToGround(double from = 0);

}  // namespace apollo::ui
