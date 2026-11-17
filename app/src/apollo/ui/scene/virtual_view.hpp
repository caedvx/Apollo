// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QRectF>
#include <functional>
#include <vector>

#include "apollo/ui/scene/scroll_view.hpp"

namespace apollo::ui {

/// The arithmetic behind VirtualList and VirtualGrid, kept apart so tests can check it without items.
namespace virtual_layout {

/// Indexes [first, last).
struct Range {
    int first = 0;
    int last = 0;
    int size() const { return last - first; }
    bool contains(int index) const { return index >= first && index < last; }
    bool operator==(const Range&) const = default;
};

/// The rows of height `stride` (row plus gap) touching content y [top, bottom), widened by `overscan` rows on each
/// side and clamped to [0, rowCount).
Range rows(double top, double bottom, double stride, int rowCount, int overscan);

struct Grid {
    int columns = 1;
    double tileWidth = 0;
    double tileHeight = 0;
    /// Tile height plus the gap below it.
    double stride = 0;
};

/// As many columns of at least `minTileWidth` as fit across `width`, stretched to fill it (the old UI toolkit's
/// GridCells.Adaptive); `heightFor` turns the tile width into its height.
Grid grid(double width, double minTileWidth, double columnGap, double rowGap, const std::function<double(double)>& heightFor);

}  // namespace virtual_layout

/// A ScrollView that shows `count` items but only creates delegates for the ones on screen (plus a few rows of
/// overscan), reusing delegates that scroll away. The factory makes a delegate; the binder fills it with item
/// `index`'s data and is called every time a delegate is (re)used. Optional header above the items scrolls with them.
class VirtualView : public ScrollView {
    Q_OBJECT

public:
    using Factory = std::function<QQuickItem*(QQuickItem* parent)>;
    using Binder = std::function<void(QQuickItem* item, int index)>;

    explicit VirtualView(QQuickItem* parent = nullptr);

    void setDelegate(Factory make, Binder bind);
    /// Every shown delegate is bound again (the data behind the indexes may have changed).
    void setCount(int count);
    int count() const { return count_; }
    /// Rebinds the shown delegates, e.g. after the playing song changed.
    void refresh();

    /// The view takes ownership. Its height is its implicit height (or its height when that is 0); it is made as
    /// wide as the content.
    void setHeader(QQuickItem* header);
    QQuickItem* header() const { return header_; }
    double headerHeight() const;

    /// Extra rows kept alive above and below the visible ones.
    void setOverscan(int rows);

    /// Scrolls the least needed for item `index` to sit fully between the paddings.
    void ensureVisible(int index, bool animated = true);
    /// The delegate showing `index`, or null when it isn't on screen.
    QQuickItem* itemAt(int index) const;
    virtual_layout::Range shown() const { return shown_; }
    /// Delegates ever created (tests: stays bounded however far the view scrolls).
    int createdCount() const { return created_; }

    /// Lays out at once instead of before the next frame (tests, or before reading itemAt()).
    void relayout();

protected:
    /// Height of all the items (without the header).
    virtual double itemsHeight() const = 0;
    /// Items touching [top, bottom), in coordinates where the first item starts at 0.
    virtual virtual_layout::Range itemsIn(double top, double bottom, int overscan) const = 0;
    /// Where item `index` goes, in the same coordinates.
    virtual QRectF itemRect(int index) const = 0;

    void viewChanged() override;
    void updatePolish() override;

private:
    QQuickItem* take();
    void bind(QQuickItem* item, int index);

    Factory make_;
    Binder bind_;
    int count_ = 0;
    int overscan_ = 2;
    int created_ = 0;
    bool rebindAll_ = false;
    QQuickItem* header_ = nullptr;
    virtual_layout::Range shown_;
    std::vector<QQuickItem*> items_;  // shown_, in order
    std::vector<QQuickItem*> spare_;
};

}  // namespace apollo::ui
