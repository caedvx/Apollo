// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/text.hpp"

#include <QFontMetricsF>
#include <QQuickWindow>
#include <QSGTextNode>
#include <QTextLayout>
#include <cmath>

namespace apollo::ui {

Text::Text(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

Text::Text(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent) : Text(parent) {
    text_ = text;
    font_ = font;
    color_ = color;
    measure();
}

void Text::setText(const QString& text) {
    text_ = text;
    measure();
    update();
}

void Text::setFont(const QFont& font) {
    font_ = font;
    measure();
    update();
}

void Text::setColor(const QColor& color) {
    color_ = color;
    update();
}

void Text::measure() {
    QFontMetricsF metrics(font_);
    setImplicitSize(std::ceil(metrics.horizontalAdvance(text_)), std::ceil(metrics.height()));
}

void Text::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) update();
}

QSGNode* Text::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGTextNode*>(old);
    if (!node) node = window()->createTextNode();
    node->clear();
    QFontMetricsF metrics(font_);
    const bool elide = width() > 0 && metrics.horizontalAdvance(text_) > width();
    QTextLayout layout(elide ? metrics.elidedText(text_, Qt::ElideRight, width()) : text_, font_);
    layout.beginLayout();
    QTextLine line = layout.createLine();
    line.setLineWidth(1e6);
    layout.endLayout();
    node->setColor(color_);
    node->setRenderType(QSGTextNode::QtRendering);
    node->addTextLayout(QPointF(0, 0), &layout);
    return node;
}

}  // namespace apollo::ui
