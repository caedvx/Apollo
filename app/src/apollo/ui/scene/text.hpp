// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QFont>
#include <QQuickItem>
#include <QString>

namespace apollo::ui {

/// One line of text, elided with "…" when wider than the item's width (0 = never elide). Its implicit size is the
/// text's own, so a parent can lay it out.
class Text : public QQuickItem {
    Q_OBJECT

public:
    explicit Text(QQuickItem* parent = nullptr);
    Text(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent = nullptr);

    void setText(const QString& text);
    void setFont(const QFont& font);
    void setColor(const QColor& color);
    const QString& text() const { return text_; }

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void measure();

    QString text_;
    QFont font_;
    QColor color_ = Qt::white;
};

}  // namespace apollo::ui
