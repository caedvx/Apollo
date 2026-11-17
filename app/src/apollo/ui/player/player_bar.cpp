// SPDX-License-Identifier: AGPL-3.0-or-later
// Stub: Plan 3 Task D replaces this file.
#include "apollo/ui/player/player_bar.hpp"

namespace apollo::ui {

PlayerBar::PlayerBar(UiContext&, services::PlayerActions&, QQuickItem* parent) : QQuickItem(parent) {}
void PlayerBar::setCompact(bool) {}
void PlayerBar::setQueueOpen(bool) {}
void PlayerBar::setArtVisible(bool) {}

}  // namespace apollo::ui
