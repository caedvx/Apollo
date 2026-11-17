// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QQuickItem>
#include <QRectF>
#include <array>
#include <optional>

namespace apollo::ui {

class GlassPrefs;
class RoundedRect;
class Spring;

/// A stretch along the selector's axis: left..right in a row, top..bottom in a column.
struct Span {
    double start;
    double end;
    bool operator==(const Span&) const = default;
};

/// Where the drop reaches when its leading edge (the side it travels toward) is `lead` of the way from `from` to
/// `to` and its trailing edge `trail` of the way: a quicker lead stretches it.
Span dropSpan(Span from, Span to, double lead, double trail);

/// The drop as drawn: its box and corner radius.
struct DropShape {
    QRectF box;
    double radius;
};

/// The drop's shape with its edges at `start` and `end` along the axis, sitting across the axis where `target`
/// (the selected option) does. An overshooting edge never turns it inside out, it just gets short; Liquid keeps its
/// volume, running thinner as it stretches.
DropShape dropShape(const QRectF& target, double start, double end, bool vertical, bool liquid);

/// The selection highlight behind a row or column of options, moving like the current GlassStyle: Frosted glides
/// whole, Balanced stretches toward the new option then gathers, Liquid also overshoots and thins as it stretches,
/// like a drop. Give it the parent's full size, put it under the options, and tell it where the selected one is.
class LiquidSelector : public QQuickItem {
    Q_OBJECT

public:
    LiquidSelector(GlassPrefs& prefs, bool vertical, const QColor& color, QQuickItem* parent = nullptr);

    /// The selected option's rect in this item's coordinates; none hides the drop (it moves on from where it was).
    void setTarget(std::optional<QRectF> target);
    std::optional<QRectF> target() const { return target_; }
    /// Where the drop's edges are right now along the axis; nullopt before it has a first target.
    std::optional<Span> edges() const;

protected:
    void updatePolish() override;

private:
    void move();

    static constexpr int BANDS = 12;

    GlassPrefs& prefs_;
    bool vertical_;
    QColor color_;
    std::optional<QRectF> target_;
    bool placed_ = false;
    Spring* start_;
    Spring* end_;
    RoundedRect* flat_;
    // Liquid's gradients, as horizontal bands: RoundedRect fills are flat, so each band is a clip window onto a
    // full-size drop with its own alpha.
    std::array<QQuickItem*, BANDS> bands_{};
    std::array<RoundedRect*, BANDS> bandFills_{};
    std::array<RoundedRect*, BANDS> bandGloss_{};
};

}  // namespace apollo::ui
