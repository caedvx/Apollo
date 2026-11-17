// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/quad.hpp"

namespace apollo::ui {

void setQuad(QSGGeometry& geometry, const QRectF& rect, const QPointF& localOrigin) {
    QSGGeometry::TexturedPoint2D* v = geometry.vertexDataAsTexturedPoint2D();
    const float l = static_cast<float>(rect.left());
    const float t = static_cast<float>(rect.top());
    const float r = static_cast<float>(rect.right());
    const float b = static_cast<float>(rect.bottom());
    const float ox = static_cast<float>(localOrigin.x());
    const float oy = static_cast<float>(localOrigin.y());
    v[0].set(l, t, l - ox, t - oy);
    v[1].set(l, b, l - ox, b - oy);
    v[2].set(r, t, r - ox, t - oy);
    v[3].set(r, b, r - ox, b - oy);
}

}  // namespace apollo::ui
