// SPDX-License-Identifier: AGPL-3.0-or-later
// Stub: Plan 3 Task B replaces this file.
#include "apollo/ui/shell/nav.hpp"

namespace apollo::ui {

TopNav::TopNav(UiContext&, QQuickItem* parent) : QQuickItem(parent) {}
void TopNav::setSelected(Dest::Kind) {}
void TopNav::setLabels(bool) {}
Rail::Rail(UiContext&, QQuickItem* parent) : QQuickItem(parent) {}
void Rail::setSelected(Dest::Kind) {}

}  // namespace apollo::ui
