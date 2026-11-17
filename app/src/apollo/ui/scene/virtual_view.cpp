// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/virtual_view.hpp"

#include <algorithm>
#include <cmath>

namespace apollo::ui {

namespace virtual_layout {

Range rows(double top, double bottom, double stride, int rowCount, int overscan) {
    if (rowCount <= 0 || stride <= 0 || bottom <= top) return {};
    const int first = static_cast<int>(std::floor(top / stride)) - overscan;
    const int last = static_cast<int>(std::ceil(bottom / stride)) + overscan;
    return {std::clamp(first, 0, rowCount), std::clamp(last, 0, rowCount)};
}

Grid grid(double width, double minTileWidth, double columnGap, double rowGap, const std::function<double(double)>& heightFor) {
    Grid g;
    if (width <= 0 || minTileWidth <= 0) return g;
    // n tiles and n-1 gaps fit when n * (tile + gap) - gap <= width.
    g.columns = std::max(1, static_cast<int>(std::floor((width + columnGap) / (minTileWidth + columnGap))));
    g.tileWidth = (width - columnGap * (g.columns - 1)) / g.columns;
    g.tileHeight = heightFor ? heightFor(g.tileWidth) : g.tileWidth;
    g.stride = g.tileHeight + rowGap;
    return g;
}

}  // namespace virtual_layout

VirtualView::VirtualView(QQuickItem* parent) : ScrollView(parent) {}

void VirtualView::setDelegate(Factory make, Binder bind) {
    make_ = std::move(make);
    bind_ = std::move(bind);
    // Delegates from an old factory may be a different kind of item: start over.
    for (QQuickItem* item : items_) delete item;
    for (QQuickItem* item : spare_) delete item;
    items_.clear();
    spare_.clear();
    shown_ = {};
    polish();
}

void VirtualView::setCount(int count) {
    count_ = std::max(0, count);
    rebindAll_ = true;
    polish();
}

void VirtualView::refresh() {
    rebindAll_ = true;
    polish();
}

void VirtualView::setHeader(QQuickItem* header) {
    if (header_ == header) return;
    delete header_;
    header_ = header;
    if (header_) {
        header_->setParentItem(content());
        header_->setParent(this);
        connect(header_, &QQuickItem::implicitHeightChanged, this, [this] { polish(); });
        connect(header_, &QQuickItem::heightChanged, this, [this] { polish(); });
    }
    polish();
}

double VirtualView::headerHeight() const {
    if (!header_ || !header_->isVisible()) return 0;
    return header_->implicitHeight() > 0 ? header_->implicitHeight() : header_->height();
}

void VirtualView::setOverscan(int rows) {
    overscan_ = std::max(0, rows);
    polish();
}

void VirtualView::ensureVisible(int index, bool animated) {
    if (index < 0 || index >= count_) return;
    setContentHeight(headerHeight() + itemsHeight());
    const QRectF rect = itemRect(index).translated(0, headerHeight());
    if (rect.top() < offset()) scrollTo(rect.top(), animated);
    else if (rect.bottom() > offset() + viewportHeight()) scrollTo(rect.bottom() - viewportHeight(), animated);
}

QQuickItem* VirtualView::itemAt(int index) const {
    return shown_.contains(index) ? items_[static_cast<size_t>(index - shown_.first)] : nullptr;
}

void VirtualView::viewChanged() { polish(); }

void VirtualView::updatePolish() { relayout(); }

void VirtualView::relayout() {
    const double headerH = headerHeight();
    if (header_) {
        header_->setPosition(QPointF(0, 0));
        header_->setWidth(content()->width());
    }
    setContentHeight(headerH + itemsHeight());

    // The part of the content inside the view, measured from the first item.
    const double top = offset() - paddingTop() - headerH;
    const virtual_layout::Range range = make_ ? itemsIn(top, top + height(), overscan_) : virtual_layout::Range{};

    // Delegates still in range keep their item (no rebind needed); the rest go to the spares.
    std::vector<QQuickItem*> next(static_cast<size_t>(range.size()), nullptr);
    for (int i = shown_.first; i < shown_.last; ++i) {
        QQuickItem* item = items_[static_cast<size_t>(i - shown_.first)];
        if (range.contains(i)) {
            next[static_cast<size_t>(i - range.first)] = item;
        } else {
            item->setVisible(false);
            spare_.push_back(item);
        }
    }
    const bool rebindAll = std::exchange(rebindAll_, false);
    for (int i = range.first; i < range.last; ++i) {
        QQuickItem*& item = next[static_cast<size_t>(i - range.first)];
        const bool fresh = item == nullptr;
        if (fresh) item = take();
        const QRectF rect = itemRect(i);
        item->setPosition(QPointF(rect.x(), headerH + rect.y()));
        item->setSize(rect.size());
        if (fresh || rebindAll) bind(item, i);
    }
    items_ = std::move(next);
    shown_ = range;
}

QQuickItem* VirtualView::take() {
    if (!spare_.empty()) {
        QQuickItem* item = spare_.back();
        spare_.pop_back();
        item->setVisible(true);
        return item;
    }
    ++created_;
    return make_(content());
}

void VirtualView::bind(QQuickItem* item, int index) {
    if (bind_) bind_(item, index);
}

}  // namespace apollo::ui
