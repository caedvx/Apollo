// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <string>

namespace apollo::ui {

/// Where the floating chrome sits around the pages; the user picks in Settings. Config names: "TopBar", "Islands".
enum class ShellLayout { TopBar, Islands };

/// Config's shell string; anything unknown is TopBar.
ShellLayout parseShellLayout(const std::string& name);

/// The shell's sizes, in logical pixels.
namespace shell_metrics {
inline constexpr double GAP = 12;
inline constexpr double QUEUE_WIDTH = 340;
inline constexpr double CAPSULE_WIDTH = 60;
inline constexpr double ISLAND_HEIGHT = 72;
inline constexpr double ISLAND_MAX = 1240;
inline constexpr double TOP_NAV_HEIGHT = 52;
inline constexpr double COMPACT_BELOW = 1000;
inline constexpr int VOLUME_STEP = 5;
inline constexpr long long SEEK_STEP_MS = 10'000;
/// Page drift on rail switches (slideInVertically { ±48 }).
inline constexpr double PAGE_DRIFT_PX = 48;
inline constexpr double BAR_RADIUS = 36;
inline constexpr double QUEUE_RADIUS = 22;
inline constexpr double HEADER_RADIUS = 26;
inline constexpr double HEADER_INSET = 14;
inline constexpr double NOTICE_LIFT = 6;
inline constexpr int NOTICE_MS = 3'000;
}  // namespace shell_metrics

/// Room the floating chrome takes at each window edge; pages keep their content out from under it.
struct ChromeInsets {
    double start = 0;
    double top = 0;
    double end = 0;
    double bottom = 0;
    bool operator==(const ChromeInsets&) const = default;
};

ChromeInsets chromeInsets(ShellLayout layout);
bool isCompact(double width);

/// Where each piece of chrome goes in a window of `size`. Items that size themselves (top nav, rail, notice) pass
/// their own size in.
namespace shell_geometry {
QRectF playerBar(QSizeF size);
/// The queue drawer's resting place (it slides in from the right edge).
QRectF queue(QSizeF size, ShellLayout layout);
QPointF topNav(QSizeF size, QSizeF nav);
QPointF rail(QSizeF size, QSizeF rail);
/// The notice pill, bottom centre above the player bar.
QPointF notice(QSizeF size, QSizeF pill);
/// The page header's glass: below the top bar, inset 14 from the page sides; height is the header's own.
QRectF header(QSizeF size, ShellLayout layout, double height);
/// The pages area: between the side insets, full height (pages run under the top bar and the player bar).
QRectF pages(QSizeF size, ShellLayout layout);
}  // namespace shell_geometry

}  // namespace apollo::ui
