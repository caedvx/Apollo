// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <functional>

#include "apollo/ui/scene/virtual_view.hpp"

namespace apollo::ui {

/// Tiles in rows filling the width (e.g. the album grid: columns at least 168 px wide, gaps 20 across and 26 down),
/// only the visible rows built. Tile height follows the tile width through `setTileHeight`.
///
///     auto* grid = new VirtualGrid(page);
///     grid->setTileHeight(&AlbumTile::heightFor);
///     grid->setDelegate([&](QQuickItem* parent) { return new AlbumTile(ui, parent); },
///                       [&](QQuickItem* item, int i) { static_cast<AlbumTile*>(item)->setAlbum(albums[i]); });
///     grid->setCount(albums.size());
class VirtualGrid : public VirtualView {
    Q_OBJECT

public:
    static constexpr double MIN_TILE = 168;
    static constexpr double COLUMN_GAP = 20;
    static constexpr double ROW_GAP = 26;

    explicit VirtualGrid(QQuickItem* parent = nullptr);

    void setMinTileWidth(double width);
    void setGaps(double column, double row);
    /// Tile height for a tile width; the default makes square tiles.
    void setTileHeight(std::function<double(double width)> heightFor);
    /// The grid as laid out for the current width.
    virtual_layout::Grid metrics() const;

protected:
    double itemsHeight() const override;
    virtual_layout::Range itemsIn(double top, double bottom, int overscan) const override;
    QRectF itemRect(int index) const override;

private:
    int rowCount(const virtual_layout::Grid& grid) const;

    double minTile_ = MIN_TILE;
    double columnGap_ = COLUMN_GAP;
    double rowGap_ = ROW_GAP;
    std::function<double(double)> heightFor_;
};

}  // namespace apollo::ui
