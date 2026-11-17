// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/virtual_list.hpp"

namespace apollo::ui {

VirtualList::VirtualList(QQuickItem* parent) : VirtualView(parent) { setOverscan(4); }

void VirtualList::setRowHeight(double height) {
    if (height <= 0 || height == rowHeight_) return;
    rowHeight_ = height;
    polish();
}

double VirtualList::itemsHeight() const { return count() * rowHeight_; }

virtual_layout::Range VirtualList::itemsIn(double top, double bottom, int overscan) const {
    return virtual_layout::rows(top, bottom, rowHeight_, count(), overscan);
}

QRectF VirtualList::itemRect(int index) const { return {0, index * rowHeight_, content()->width(), rowHeight_}; }

}  // namespace apollo::ui
