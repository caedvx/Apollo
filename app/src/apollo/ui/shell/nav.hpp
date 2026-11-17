// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include "apollo/ui/shell/dest.hpp"

namespace apollo::ui {

struct UiContext;

/// The destinations along the top as a glass pill with a liquid selection drop (shell "TopBar"); labels hide when
/// compact. Port of AppShell TopNav + common/LiquidSelector. Sizes itself; the shell centres it.
class TopNav : public QQuickItem {
    Q_OBJECT
public:
    explicit TopNav(UiContext& ui, QQuickItem* parent = nullptr);
    void setSelected(Dest::Kind kind);
    void setLabels(bool labels);
signals:
    void selected(Dest::Kind kind);
};

/// The destinations as a column of icons in a glass capsule for the side shell ("Islands"); Settings at the foot.
/// Port of AppShell Rail/RailButton + LiquidSelector.
class Rail : public QQuickItem {
    Q_OBJECT
public:
    explicit Rail(UiContext& ui, QQuickItem* parent = nullptr);
    void setSelected(Dest::Kind kind);
signals:
    void selected(Dest::Kind kind);
};

}  // namespace apollo::ui
