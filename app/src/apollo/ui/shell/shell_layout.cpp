// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/shell_layout.hpp"

#include <algorithm>

namespace apollo::ui {

using namespace shell_metrics;

ShellLayout parseShellLayout(const std::string& name) {
    return name == "Islands" ? ShellLayout::Islands : ShellLayout::TopBar;
}

ChromeInsets chromeInsets(ShellLayout layout) {
    const bool side = layout == ShellLayout::Islands;
    return {
        .start = side ? GAP + CAPSULE_WIDTH + GAP : GAP,
        .top = side ? 0 : GAP + TOP_NAV_HEIGHT,
        .end = GAP,
        .bottom = GAP + ISLAND_HEIGHT + GAP,
    };
}

bool isCompact(double width) { return width < COMPACT_BELOW; }

namespace shell_geometry {

QRectF playerBar(QSizeF size) {
    const double width = std::clamp(size.width() - 2 * GAP, 0.0, ISLAND_MAX);
    return {(size.width() - width) / 2, size.height() - GAP - ISLAND_HEIGHT, width, ISLAND_HEIGHT};
}

QRectF queue(QSizeF size, ShellLayout layout) {
    const double top = GAP + (layout == ShellLayout::TopBar ? TOP_NAV_HEIGHT + GAP : 0);
    const double bottom = GAP + ISLAND_HEIGHT + GAP;
    return {size.width() - GAP - QUEUE_WIDTH, top, QUEUE_WIDTH, std::max(0.0, size.height() - top - bottom)};
}

QPointF topNav(QSizeF size, QSizeF nav) { return {(size.width() - nav.width()) / 2, GAP}; }

QPointF rail(QSizeF size, QSizeF rail) {
    const double room = size.height() - (ISLAND_HEIGHT + GAP);
    return {GAP, (room - rail.height()) / 2};
}

QPointF notice(QSizeF size, QSizeF pill) {
    const double bottom = GAP + ISLAND_HEIGHT + GAP + NOTICE_LIFT;
    return {(size.width() - pill.width()) / 2, size.height() - bottom - pill.height()};
}

QRectF header(QSizeF size, ShellLayout layout, double height) {
    const ChromeInsets in = chromeInsets(layout);
    const double left = in.start + HEADER_INSET;
    return {left, in.top + GAP, std::max(0.0, size.width() - left - in.end - HEADER_INSET), height};
}

QRectF pages(QSizeF size, ShellLayout layout) {
    const ChromeInsets in = chromeInsets(layout);
    return {in.start, 0, std::max(0.0, size.width() - in.start - in.end), size.height()};
}

}  // namespace shell_geometry

}  // namespace apollo::ui
