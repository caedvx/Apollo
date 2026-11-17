// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QQuickItem>

namespace apollo::ui {

/// A filled rounded rectangle with an optional hairline border, drawn from its signed distance so edges stay smooth.
class RoundedRect : public QQuickItem {
    Q_OBJECT

public:
    explicit RoundedRect(QQuickItem* parent = nullptr);

    void setColor(const QColor& color);
    void setRadius(double radius);
    void setBorder(const QColor& color, double width);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    QColor color_ = Qt::transparent;
    QColor borderColor_ = Qt::transparent;
    double radius_ = 0;
    double borderWidth_ = 0;
};

}  // namespace apollo::ui
