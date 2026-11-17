// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QQuickItem>
#include <QString>

namespace apollo::ui {

/// A Material icon from app/icons (":/icons/<name>.svg"), drawn at the item's size in `color`, sharp at any
/// device pixel ratio. Names are the Material snake_case names, e.g. "play_arrow".
class Icon : public QQuickItem {
    Q_OBJECT

public:
    Icon(const QString& name, const QColor& color, double size, QQuickItem* parent = nullptr);

    void setName(const QString& name);
    void setColor(const QColor& color);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    QString name_;
    QColor color_;
    bool changed_ = true;
};

}  // namespace apollo::ui
