// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/controls/hover_background.hpp"

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

HoverBackground::HoverBackground(Pressable* target, double radius, const QColor& color)
    : RoundedRect(target), color_(color) {
    setRadius(radius);
    setZ(-1);
    fade_ = new Tween(0, [this](double t) {
        QColor c = color_;
        c.setAlphaF(static_cast<float>(color_.alphaF() * t));
        setColor(c);
    }, this);
    fade_->jump(target->hovered() ? 1 : 0);
    connect(target, &Pressable::hoveredChanged, this, [this](bool hovered) { fade_->to(hovered ? 1 : 0, motion::QUICK); });
    connect(target, &QQuickItem::widthChanged, this, &HoverBackground::fit);
    connect(target, &QQuickItem::heightChanged, this, &HoverBackground::fit);
    fit();
}

void HoverBackground::fit() {
    if (parentItem()) setSize(parentItem()->size());
}

}  // namespace apollo::ui
