// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/desktop/window_size.hpp"

#include <QScreen>
#include <QWindow>
#include <algorithm>

namespace apollo::ui {

namespace {
constexpr double FILL_WIDTH = 0.9;
constexpr double FILL_HEIGHT = 0.85;
constexpr double PANEL_FLOATING = 420;
constexpr double PANEL_SHARE = 0.3;
constexpr double PANEL_MIN = 520;
constexpr double PANEL_MAX = 600;
}  // namespace

bool fillsScreen(Qt::WindowStates states, QSizeF window, QSizeF screen) {
    if (states & (Qt::WindowMaximized | Qt::WindowFullScreen)) return true;
    if (screen.isEmpty()) return false;
    return window.width() >= screen.width() * FILL_WIDTH && window.height() >= screen.height() * FILL_HEIGHT;
}

double sidePanelWidth(bool filled, double windowWidth) {
    if (!filled) return PANEL_FLOATING;
    return std::clamp(windowWidth * PANEL_SHARE, PANEL_MIN, PANEL_MAX);
}

WindowFill::WindowFill(QWindow& window, QObject* parent) : QObject(parent), window_(&window) {
    connect(&window, &QWindow::windowStateChanged, this, &WindowFill::update);
    connect(&window, &QWindow::widthChanged, this, &WindowFill::update);
    connect(&window, &QWindow::heightChanged, this, &WindowFill::update);
    connect(&window, &QWindow::screenChanged, this, [this] {
        watchScreen();
        update();
    });
    watchScreen();
    filled_ = fillsScreen(window.windowStates(), window.size(), window.screen() ? window.screen()->size() : QSizeF());
}

// The screen itself can change size (a new mode, a monitor rotated), so its geometry is watched too.
void WindowFill::watchScreen() {
    disconnect(screenGeometry_);
    if (window_ && window_->screen())
        screenGeometry_ = connect(window_->screen(), &QScreen::geometryChanged, this, &WindowFill::update);
}

void WindowFill::update() {
    if (!window_) return;
    const QScreen* screen = window_->screen();
    const bool next = fillsScreen(window_->windowStates(), window_->size(), screen ? screen->size() : QSizeF());
    if (next == filled_) return;
    filled_ = next;
    emit filledChanged(filled_);
}

}  // namespace apollo::ui
