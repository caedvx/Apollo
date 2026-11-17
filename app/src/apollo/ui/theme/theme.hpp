// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QEasingCurve>
#include <QFont>

namespace apollo::ui {

/// The device's own palette (Waybar/Hyprland): pure black, pure white, white at fixed alphas.
namespace colors {
inline const QColor Bg{0, 0, 0};
inline const QColor Surface1{0x0B, 0x0B, 0x0B};
inline const QColor Surface2{0x12, 0x12, 0x12};
inline const QColor Surface3{0x1C, 0x1C, 0x1C};
inline QColor white(double alpha) { return QColor::fromRgbF(1, 1, 1, static_cast<float>(alpha)); }
inline const QColor Outline = white(0.11);
inline const QColor OutlineStrong = white(0.18);
inline const QColor OnBg{255, 255, 255};
inline const QColor OnBgMuted = white(0.56);
inline const QColor Faint = white(0.35);
inline const QColor Glass = white(0.045);
inline const QColor OnTintMuted = white(0.66);
inline const QColor Error{0xF8, 0x71, 0x71};
inline const QColor Warning{0xFB, 0xBF, 0x24};
}  // namespace colors

/// The house curve (expo-out): things lock into place, nothing bounces.
namespace motion {
inline constexpr int QUICK = 160;
inline constexpr int MOVE = 320;
inline constexpr int SCENE = 420;
inline constexpr int FADE_OUT_FAST = 90;
inline constexpr int FADE_IN_AFTER = 240;
inline constexpr int FADE_IN_DELAY = 70;
/// Page changes drift sideways by this fraction of the width; Now Playing rises by NOW_PLAYING_RISE of the height.
inline constexpr double PAGE_DRIFT = 1.0 / 24.0;
inline constexpr double NOW_PLAYING_RISE = 1.0 / 6.0;
QEasingCurve expoOut();
/// Development only: APOLLO_SLOWMO stretches every duration so motion can be filmed frame by frame.
int ms(int duration);
}  // namespace motion

/// Geist for reading, Geist Mono for numbers; sizes in logical pixels (the old UI toolkit sp at density 1).
namespace type {
/// Registers the bundled fonts; call once after the QGuiApplication exists.
void loadFonts();
QFont display();  // 24 bold, -0.025 em
QFont title();    // 18 semibold
QFont section();  // 14 semibold
QFont body();     // 13 medium
QFont detail();   // 11 regular, muted
QFont label();    // mono 10.5 medium, +0.02 em
QFont num();      // mono 11 medium
}  // namespace type

/// Layout metrics from DESIGN.md, in logical pixels.
namespace metrics {
inline constexpr double RAIL = 72;
inline constexpr double QUEUE = 340;
inline constexpr double QUEUE_DOCK_FROM = 1180;
inline constexpr double PLAYER_BAR = 84;
inline constexpr double BADGE_FROM = 1000;
inline constexpr double GUTTER = 28;
inline constexpr double PANEL_RADIUS = 12;
}  // namespace metrics

}  // namespace apollo::ui
