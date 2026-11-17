// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QPointer>

namespace apollo::ui {

class Backdrop;

enum class GlassStyle { Frosted, Balanced, Liquid };

/// How a piece of glass bends the backdrop, in logical pixels (the old UI toolkit dp).
struct Lens {
    double bevel;
    double depth;
    double chroma;
    double dim;
    double shine;
    double frost;
    double shadow;
    double zoom = 1;
    /// Milkiness of the glass body, 0..1.
    double lift = 0;
    /// A soft reflection across the top, as on a bubble.
    double gloss = 0;
    /// How much of `dim` the rim keeps: under 1 the bent edge glows brighter than the middle.
    double rimDim = 0.55;
};

namespace lenses {
/// Liquid is clear glass with a deep rim; Frosted is matte, barely curved; Balanced sits between.
Lens panel(GlassStyle style);
/// For panels full of text over a busy page: more frost and dim.
Lens dense(Lens lens);
/// A card holding one thing on a page.
Lens card();
/// A clear dome for round buttons, magnifying a little at its centre.
Lens orb();
}  // namespace lenses

/// Floating glass: the backdrop under it bent at the rim, dimmed in the middle for legible text, lit along the
/// top-left edge. Children (text, icons) draw on top of it.
class Glass : public QQuickItem {
    Q_OBJECT

public:
    Glass(Backdrop& backdrop, const Lens& lens, double radius, QQuickItem* parent = nullptr);

    void setLens(const Lens& lens);
    void setRadius(double radius);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    Backdrop& backdrop_;
    Lens lens_;
    double radius_;
};

}  // namespace apollo::ui
