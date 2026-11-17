// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/rounded_rect.hpp"

#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <cstring>

#include "apollo/ui/scene/quad.hpp"

namespace apollo::ui {

namespace {

class RoundedMaterial : public QSGMaterial {
public:
    RoundedMaterial() { setFlag(Blending); }
    QSGMaterialType* type() const override {
        static QSGMaterialType kind;
        return &kind;
    }
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override;
    int compare(const QSGMaterial* other) const override {
        const auto* o = static_cast<const RoundedMaterial*>(other);
        return std::memcmp(&values, &o->values, sizeof values);
    }

    // Laid out as the shader's uniform block after the matrix and opacity (std140 offsets in comments).
    struct Values {
        float size[2];      // 72
        float radius;       // 80
        float borderWidth;  // 84
        float pad[2];       // 88
        float fill[4];      // 96, premultiplied
        float border[4];    // 112, premultiplied
    } values{};
};

class RoundedShader : public QSGMaterialShader {
public:
    RoundedShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/shaders/rounded.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/shaders/rounded.frag.qsb"));
    }
    bool updateUniformData(RenderState& state, QSGMaterial* material, QSGMaterial*) override {
        QByteArray* buffer = state.uniformData();
        char* data = buffer->data();
        if (state.isMatrixDirty()) std::memcpy(data, state.combinedMatrix().constData(), 64);
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            std::memcpy(data + 64, &opacity, 4);
        }
        const auto& v = static_cast<RoundedMaterial*>(material)->values;
        std::memcpy(data + 72, &v, sizeof v);
        return true;
    }
};

QSGMaterialShader* RoundedMaterial::createShader(QSGRendererInterface::RenderMode) const { return new RoundedShader; }

void premultiplied(const QColor& c, float out[4]) {
    const float a = c.alphaF();
    out[0] = c.redF() * a;
    out[1] = c.greenF() * a;
    out[2] = c.blueF() * a;
    out[3] = a;
}

}  // namespace

RoundedRect::RoundedRect(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

void RoundedRect::setColor(const QColor& color) {
    color_ = color;
    update();
}

void RoundedRect::setRadius(double radius) {
    radius_ = radius;
    update();
}

void RoundedRect::setBorder(const QColor& color, double width) {
    borderColor_ = color;
    borderWidth_ = width;
    update();
}

QSGNode* RoundedRect::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGGeometryNode*>(old);
    if (!node) {
        node = new QSGGeometryNode;
        node->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4));
        node->geometry()->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        node->setMaterial(new RoundedMaterial);
        node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
    }
    // One pixel past the edge so the smoothed rim isn't cut off.
    setQuad(*node->geometry(), QRectF(-1, -1, width() + 2, height() + 2), QPointF(0, 0));
    auto& v = static_cast<RoundedMaterial*>(node->material())->values;
    v.size[0] = static_cast<float>(width());
    v.size[1] = static_cast<float>(height());
    v.radius = static_cast<float>(radius_);
    v.borderWidth = static_cast<float>(borderWidth_);
    premultiplied(color_, v.fill);
    premultiplied(borderColor_, v.border);
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return node;
}

}  // namespace apollo::ui
