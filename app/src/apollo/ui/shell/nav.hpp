// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <vector>

#include "apollo/ui/shell/dest.hpp"

namespace apollo::ui {

struct UiContext;
class ApolloMark;
class Glass;
class LiquidSelector;
class NavTab;
class RailButton;
class RoundedRect;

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

private:
    void layout();

    Glass* glass_;
    LiquidSelector* selector_;
    ApolloMark* mark_;
    std::vector<NavTab*> tabs_;
    Dest::Kind selected_ = Dest::Kind::Home;
    bool labels_ = true;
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

private:
    void layout();

    Glass* glass_;
    LiquidSelector* selector_;
    RoundedRect* divider_;
    std::vector<RailButton*> buttons_;
    Dest::Kind selected_ = Dest::Kind::Home;
};

}  // namespace apollo::ui
