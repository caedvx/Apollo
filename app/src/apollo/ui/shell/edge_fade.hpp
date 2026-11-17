// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QQuickItem>
#include <utility>
#include <vector>

namespace apollo::ui {

/// A top-to-bottom gradient filling the item (the old UI toolkit Brush.verticalGradient), for the scroll edges where content
/// runs under the top bar and the player bar. Stops are (position 0..1, colour), in order.
class EdgeFade : public QQuickItem {
    Q_OBJECT

public:
    using Stops = std::vector<std::pair<double, QColor>>;

    EdgeFade(Stops stops, QQuickItem* parent = nullptr);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    Stops stops_;
};

}  // namespace apollo::ui
