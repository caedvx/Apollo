// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <vector>

#include "apollo/ui/pages/home_sort.hpp"

namespace apollo::ui {

struct UiContext;
class LiquidSelector;
class Pressable;

/// Home's sort chips (Pages SortChips, Library Chip): outlined pills, the chosen one under a white drop that
/// moves like the current glass style. Wraps onto more lines when narrow. Set its width; it sets its implicit height.
class HomeChips : public QQuickItem {
    Q_OBJECT

public:
    HomeChips(UiContext& ui, HomeSort selected, QQuickItem* parent = nullptr);

    void setSelected(HomeSort sort);
    /// The chip for `sort` (tests).
    Pressable* chip(HomeSort sort) const;

signals:
    void picked(HomeSort sort);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    class Chip;
    void layout();

    HomeSort selected_;
    LiquidSelector* selector_;
    std::vector<Chip*> chips_;
};

}  // namespace apollo::ui
