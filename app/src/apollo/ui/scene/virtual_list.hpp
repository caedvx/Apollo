// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "apollo/ui/scene/virtual_view.hpp"

namespace apollo::ui {

/// A long list of equal-height rows (songs), only the visible ones built. Rows are as wide as the content.
///
///     auto* list = new VirtualList(page);
///     list->setRowHeight(SongRow::heightFor(false));
///     list->setDelegate([&](QQuickItem* parent) { return new SongRow(ui, parent); },
///                       [&](QQuickItem* item, int i) { static_cast<SongRow*>(item)->setSong(songs[i], i + 1); });
///     list->setCount(songs.size());
class VirtualList : public VirtualView {
    Q_OBJECT

public:
    explicit VirtualList(QQuickItem* parent = nullptr);

    void setRowHeight(double height);
    double rowHeight() const { return rowHeight_; }

protected:
    double itemsHeight() const override;
    virtual_layout::Range itemsIn(double top, double bottom, int overscan) const override;
    QRectF itemRect(int index) const override;

private:
    double rowHeight_ = 48;
};

}  // namespace apollo::ui
