// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QRectF>

class QQuickShaderEffectSource;
class QSGTextureProvider;

namespace apollo::ui {

/// What the floating glass looks through: `source` (the pages and art under the chrome) rendered into a mipmapped
/// texture every frame. Uses Qt's private ShaderEffectSource, the only way to get an item tree as a texture without
/// Qt Quick markup; this file (with ItemLayer below) is the one place that touches it.
class Backdrop {
public:
    /// The effect source is created as a child of `host`, which must be in the same window as `source` and must not
    /// be inside `source`.
    Backdrop(QQuickItem* source, QQuickItem* host);

    QQuickItem* source() const { return source_; }
    /// Render thread only (from updatePaintNode).
    QSGTextureProvider* textureProvider() const;

private:
    QQuickItem* source_;
    QQuickShaderEffectSource* effect_;
};

/// Another item's subtree drawn as one picture, live, by an item of its own (the same private ShaderEffectSource).
/// While the layer exists the source is hidden where it stands, though it still lays out and takes input; destroy
/// the layer to give it back. Uses: fading a group as one (parts that overlap don't show through each other) and
/// flying an item somewhere else on screen (SharedElements).
///
///     ItemLayer layer(caseAndDisc, caseAndDisc->parentItem());
///     layer.place(QRectF(caseAndDisc->position(), caseAndDisc->size()));
///     layer.view()->setOpacity(0.5);
class ItemLayer {
public:
    /// The drawing item is created as a child of `host`, which must not be inside `source`. Without `drawn` the
    /// layer only hides the source.
    ItemLayer(QQuickItem* source, QQuickItem* host, bool drawn = true);
    ~ItemLayer();
    ItemLayer(const ItemLayer&) = delete;
    ItemLayer& operator=(const ItemLayer&) = delete;

    /// Draws (and hides) another item instead, keeping the view where it is.
    void setSource(QQuickItem* source);
    QQuickItem* source() const;
    /// The item that draws the picture: give it opacity and z like any other.
    QQuickItem* view() const;
    /// The picture reaches this share of the source's size past each edge, for parts that overhang their box (a
    /// turned case, a lid mid-swing).
    void setBleed(double share);
    /// The largest box the picture will be placed in: the texture is rendered at that size (or the source's,
    /// whichever is larger), so a small source drawn big stays sharp. Set once per flight, not every frame.
    void setLargest(QSizeF largest);
    /// Puts the picture in `box` (the host's coordinates): the source's own box scaled to fit inside it, keeping its
    /// shape, centred. Cases and discs keep their shape inside their box, so this is what they would draw there.
    void place(const QRectF& box);

private:
    QPointer<QQuickShaderEffectSource> effect_;
    double bleed_ = 0;
    QSizeF largest_;
};

}  // namespace apollo::ui
