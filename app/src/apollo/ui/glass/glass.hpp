// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include "apollo/ui/theme/glass_prefs.hpp"

namespace apollo::ui {

class Backdrop;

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

/// Which lens a piece of glass uses. Panel and DensePanel follow the user's GlassStyle.
enum class GlassKind { Panel, DensePanel, Card, Orb };

Lens lensFor(GlassKind kind, GlassStyle style);

/// Floating glass: the backdrop under it bent at the rim, dimmed in the middle for legible text, lit along the
/// top-left edge, with a soft shadow beneath. Children (text, icons) draw on top of it. Follows GlassPrefs live.
class Glass : public QQuickItem {
    Q_OBJECT

public:
    Glass(Backdrop& backdrop, GlassPrefs& prefs, GlassKind kind, double radius, QQuickItem* parent = nullptr);

    void setKind(GlassKind kind);
    void setRadius(double radius);
    /// Pill shape: radius = half the height, kept as the item resizes.
    void setPill(bool pill);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    double radius() const;

    Backdrop& backdrop_;
    GlassPrefs& prefs_;
    GlassKind kind_;
    double radius_;
    bool pill_ = false;
};

}  // namespace apollo::ui
