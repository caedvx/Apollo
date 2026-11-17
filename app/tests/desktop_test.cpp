// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <QScreen>
#include <QWindow>
#include <vector>

#include "apollo/ui/desktop/app_identity.hpp"
#include "apollo/ui/desktop/jank_log.hpp"
#include "apollo/ui/desktop/window_size.hpp"

using namespace apollo::ui;

TEST_CASE("fillsScreen: maximized or fullscreen always fills") {
    const QSizeF screen(2560, 1440);
    CHECK(fillsScreen(Qt::WindowMaximized, {800, 600}, screen));
    CHECK(fillsScreen(Qt::WindowFullScreen, {800, 600}, screen));
    CHECK(fillsScreen(Qt::WindowMaximized, {800, 600}, QSizeF()));
}

TEST_CASE("fillsScreen: a floating window fills from 90 % wide and 85 % tall") {
    const QSizeF screen(2000, 1000);
    CHECK(fillsScreen(Qt::WindowNoState, {1800, 850}, screen));
    CHECK(fillsScreen(Qt::WindowNoState, {2000, 1000}, screen));
    CHECK_FALSE(fillsScreen(Qt::WindowNoState, {1799, 1000}, screen));
    CHECK_FALSE(fillsScreen(Qt::WindowNoState, {2000, 849}, screen));
    CHECK_FALSE(fillsScreen(Qt::WindowNoState, {1280, 820}, screen));
    // A Hyprland-tiled window on a 1080p screen, under Waybar and inside gaps.
    CHECK(fillsScreen(Qt::WindowNoState, {1900, 1030}, {1920, 1080}));
    CHECK_FALSE(fillsScreen(Qt::WindowNoState, {1280, 820}, QSizeF()));
}

TEST_CASE("sidePanelWidth: 420 floating, 30 % of the window clamped to 520..600 when filled") {
    CHECK(sidePanelWidth(false, 3000) == Catch::Approx(420));
    CHECK(sidePanelWidth(true, 1000) == Catch::Approx(520));
    CHECK(sidePanelWidth(true, 1900) == Catch::Approx(570));
    CHECK(sidePanelWidth(true, 2560) == Catch::Approx(600));
}

TEST_CASE("WindowFill follows the window's size against its screen") {
    QWindow window;
    QScreen* screen = window.screen();
    REQUIRE(screen != nullptr);
    const QSize full = screen->size();
    window.resize(full.width() / 2, full.height() / 2);
    window.show();
    QCoreApplication::processEvents();

    WindowFill fill(window);
    CHECK_FALSE(fill.filled());
    std::vector<bool> changes;
    QObject::connect(&fill, &WindowFill::filledChanged, [&](bool filled) { changes.push_back(filled); });

    window.resize(full);
    QCoreApplication::processEvents();
    CHECK(fill.filled());
    window.resize(full.width() / 2, full.height() / 2);
    QCoreApplication::processEvents();
    CHECK_FALSE(fill.filled());
    CHECK(changes == std::vector<bool>{true, false});
}

TEST_CASE("JankLog reports only frame gaps over 40 ms") {
    QQuickWindow window;
    std::vector<qint64> reported;
    JankLog log(window, [&](qint64 ms) { reported.push_back(ms); });
    log.frame(1000);
    log.frame(1016);
    log.frame(1056);
    log.frame(1097);
    log.frame(1300);
    CHECK(reported == std::vector<qint64>{41, 203});
}

TEST_CASE("appIcon renders the Apollo mark from resources") {
    const QIcon icon = appIcon();
    REQUIRE_FALSE(icon.isNull());
    const QImage image = icon.pixmap(QSize(256, 256)).toImage();
    REQUIRE(image.size() == QSize(256, 256));
    // Transparent corners outside the rounded tile, the near-black tile, the light star at its top centre.
    CHECK(qAlpha(image.pixel(1, 1)) == 0);
    CHECK(image.pixelColor(30, 128).red() < 20);
    CHECK(image.pixelColor(30, 128).alpha() == 255);
    bool light = false;
    for (int y = 40; y < 128 && !light; ++y) light = image.pixelColor(128, y).lightness() > 200;
    CHECK(light);
}

TEST_CASE("applyAppIdentity: icon, desktop entry, and closing the window quits") {
    QGuiApplication::setQuitOnLastWindowClosed(false);
    applyAppIdentity();
    CHECK(QGuiApplication::quitOnLastWindowClosed());
    CHECK(QGuiApplication::desktopFileName() == QStringLiteral("apollo"));
    CHECK_FALSE(QGuiApplication::windowIcon().isNull());
}
