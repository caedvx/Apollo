// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QSizeF>
#include <Qt>

class QWindow;

namespace apollo::ui {

/// Maximized or fullscreen, or tiled to fill the screen by a window manager that never says so (Hyprland):
/// at least 90 % of the screen's width and 85 % of its height (Main fillsScreen). Sizes in logical pixels.
bool fillsScreen(Qt::WindowStates states, QSizeF window, QSizeF screen);

/// Width of the Now Playing sidebar: fixed in a floating window, a share of the screen once the window fills it
/// (WindowSize sidePanelWidth).
double sidePanelWidth(bool filled, double windowWidth);

/// Keeps fillsScreen() up to date for one window as it is resized, maximized or moved to another screen
/// (Main's derivedStateOf around fillsScreen, provided to the UI as LocalWindowFilled).
class WindowFill : public QObject {
    Q_OBJECT

public:
    explicit WindowFill(QWindow& window, QObject* parent = nullptr);

    bool filled() const { return filled_; }

signals:
    void filledChanged(bool filled);

private:
    void watchScreen();
    void update();

    QPointer<QWindow> window_;
    QMetaObject::Connection screenGeometry_;
    bool filled_ = false;
};

}  // namespace apollo::ui
