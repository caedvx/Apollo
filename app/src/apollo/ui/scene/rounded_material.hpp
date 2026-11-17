// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QSGMaterial>

namespace apollo::ui {

/// The signed-distance rounded rectangle (shaders/rounded.*): fill, inner border, and a blur for soft shadows.
/// Geometry uses QSGGeometry::defaultAttributes_TexturedPoint2D with local pixel coordinates (see quad.hpp).
class RoundedMaterial : public QSGMaterial {
public:
    RoundedMaterial() { setFlag(Blending); }
    QSGMaterialType* type() const override;
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override;
    int compare(const QSGMaterial* other) const override;

    // The shader's uniform block after the matrix and opacity (std140 offsets in comments).
    struct Values {
        float size[2];      // 72
        float radius;       // 80
        float borderWidth;  // 84
        float blur;         // 88: 0 = crisp edge; otherwise the edge fades over this many pixels each way
        float pad;          // 92
        float fill[4];      // 96, premultiplied
        float border[4];    // 112, premultiplied
    } values{};
};

void setPremultiplied(const QColor& color, float out[4]);

}  // namespace apollo::ui
