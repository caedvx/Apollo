// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/virtual_grid.hpp"

#include <algorithm>

namespace apollo::ui {

VirtualGrid::VirtualGrid(QQuickItem* parent) : VirtualView(parent) { setOverscan(1); }

void VirtualGrid::setMinTileWidth(double width) {
    minTile_ = width;
    polish();
}

void VirtualGrid::setGaps(double column, double row) {
    columnGap_ = column;
    rowGap_ = row;
    polish();
}

void VirtualGrid::setTileHeight(std::function<double(double)> heightFor) {
    heightFor_ = std::move(heightFor);
    polish();
}

virtual_layout::Grid VirtualGrid::metrics() const {
    return virtual_layout::grid(content()->width(), minTile_, columnGap_, rowGap_, heightFor_);
}

int VirtualGrid::rowCount(const virtual_layout::Grid& grid) const {
    return (count() + grid.columns - 1) / grid.columns;
}

double VirtualGrid::itemsHeight() const {
    const virtual_layout::Grid grid = metrics();
    const int rows = rowCount(grid);
    // No gap after the last row.
    return rows > 0 ? rows * grid.stride - rowGap_ : 0;
}

virtual_layout::Range VirtualGrid::itemsIn(double top, double bottom, int overscan) const {
    const virtual_layout::Grid grid = metrics();
    const virtual_layout::Range rows = virtual_layout::rows(top, bottom, grid.stride, rowCount(grid), overscan);
    return {rows.first * grid.columns, std::min(count(), rows.last * grid.columns)};
}

QRectF VirtualGrid::itemRect(int index) const {
    const virtual_layout::Grid grid = metrics();
    const int row = index / grid.columns;
    const int column = index % grid.columns;
    return {column * (grid.tileWidth + columnGap_), row * grid.stride, grid.tileWidth, grid.tileHeight};
}

}  // namespace apollo::ui
