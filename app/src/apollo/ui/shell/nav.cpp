// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/nav.hpp"

#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/shell/liquid_selector.hpp"
#include "apollo/ui/shell/nav_items.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

using namespace navMetrics;

TopNav::TopNav(UiContext& ui, QQuickItem* parent)
    : QQuickItem(parent),
      glass_(new Glass(ui.chrome, ui.glass, GlassKind::Panel, TOP_HEIGHT / 2, this)),
      selector_(new LiquidSelector(ui.glass, false, colors::white(0.16), this)),
      mark_(new ApolloMark(MARK, this)) {
    glass_->setPill(true);
    for (const RailItem& item : navItems()) {
        auto* tab = new NavTab(item, this);
        connect(tab, &Pressable::clicked, this, [this, kind = item.kind] { emit selected(kind); });
        tabs_.push_back(tab);
    }
    setSelected(selected_);
}

void TopNav::setSelected(Dest::Kind kind) {
    selected_ = kind;
    for (NavTab* tab : tabs_) tab->setSelected(tab->kind() == kind);
    layout();
}

void TopNav::setLabels(bool labels) {
    if (labels_ == labels) return;
    labels_ = labels;
    layout();
}

void TopNav::layout() {
    // A row: the mark, then the tabs 2 px apart, 6 px in from the pill's ends.
    double x = TOP_PAD + MARK_PAD;
    mark_->setPosition(QPointF(x, (TOP_HEIGHT - MARK) / 2));
    x += MARK + MARK_PAD;
    std::optional<QRectF> target;
    for (NavTab* tab : tabs_) {
        x += TOP_SPACING;
        tab->setLabel(labels_);
        tab->setPosition(QPointF(x, (TOP_HEIGHT - TAB_HEIGHT) / 2));
        if (tab->kind() == selected_) target = QRectF(tab->position(), tab->size());
        x += tab->width();
    }
    const QSizeF size(x + TOP_PAD, TOP_HEIGHT);
    setImplicitSize(size.width(), size.height());
    setSize(size);
    glass_->setSize(size);
    selector_->setSize(size);
    selector_->setTarget(target);
}

Rail::Rail(UiContext& ui, QQuickItem* parent)
    : QQuickItem(parent),
      glass_(new Glass(ui.chrome, ui.glass, GlassKind::Panel, CAPSULE_RADIUS, this)),
      selector_(new LiquidSelector(ui.glass, true, colors::white(0.16), this)),
      divider_(new RoundedRect(this)) {
    divider_->setColor(colors::white(0.14));
    for (const RailItem& item : navItems()) {
        auto* button = new RailButton(item, ui.glass, this);
        connect(button, &Pressable::clicked, this, [this, kind = item.kind] { emit selected(kind); });
        buttons_.push_back(button);
    }
    setSelected(selected_);
}

void Rail::setSelected(Dest::Kind kind) {
    selected_ = kind;
    for (RailButton* button : buttons_) button->setSelected(button->kind() == kind);
    layout();
}

void Rail::layout() {
    // A column hugging its height: buttons 4 px apart, 8 px in from the ends, a short line before Settings.
    double y = RAIL_PAD;
    std::optional<QRectF> target;
    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        if (i > 0) y += RAIL_SPACING;
        if (i + 1 == buttons_.size()) {
            divider_->setPosition(QPointF((CAPSULE_WIDTH - 24) / 2, y + RAIL_DIVIDER_PAD));
            divider_->setSize(QSizeF(24, 1));
            y += RAIL_DIVIDER_PAD * 2 + 1 + RAIL_SPACING;
        }
        RailButton* button = buttons_[i];
        button->setPosition(QPointF((CAPSULE_WIDTH - RAIL_BUTTON) / 2, y));
        if (button->kind() == selected_) target = QRectF(button->position(), button->size());
        y += RAIL_BUTTON;
    }
    const QSizeF size(CAPSULE_WIDTH, y + RAIL_PAD);
    setImplicitSize(size.width(), size.height());
    setSize(size);
    glass_->setSize(size);
    selector_->setSize(size);
    selector_->setTarget(target);
}

}  // namespace apollo::ui
