// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

class QQuickShaderEffectSource;
class QSGTextureProvider;

namespace apollo::ui {

/// What the floating glass looks through: `source` (the pages and art under the chrome) rendered into a mipmapped
/// texture every frame. Uses Qt's private ShaderEffectSource, the only way to get an item tree as a texture without
/// Qt Quick markup; this file is the one place that touches Qt private API.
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

}  // namespace apollo::ui
