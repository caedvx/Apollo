// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/rounded_image.hpp"

#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGTexture>
#include <cstring>
#include <memory>

#include "apollo/ui/scene/quad.hpp"
#include "apollo/ui/scene/rounded_material.hpp"

namespace apollo::ui {

namespace {

/// shaders/cover.*: the rounded edge, the cropped texture and the placeholder fill.
class CoverMaterial : public QSGMaterial {
public:
    CoverMaterial() { setFlag(Blending); }
    QSGMaterialType* type() const override {
        static QSGMaterialType kind;
        return &kind;
    }
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override;
    int compare(const QSGMaterial* other) const override {
        const auto* o = static_cast<const CoverMaterial*>(other);
        if (texture != o->texture) return texture < o->texture ? -1 : 1;
        return std::memcmp(&values, &o->values, sizeof values);
    }

    QSGTexture* texture = nullptr;
    // The uniform block after the matrix and opacity (std140 offsets in comments).
    struct Values {
        float size[2];    // 72
        float radius;     // 80
        float reveal;     // 84
        float pad[2];     // 88
        float fill[4];    // 96, premultiplied
        float source[4];  // 112: texture x, y, width, height (0..1)
    } values{};
};

class CoverShader : public QSGMaterialShader {
public:
    CoverShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/shaders/cover.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/shaders/cover.frag.qsb"));
    }
    bool updateUniformData(RenderState& state, QSGMaterial* material, QSGMaterial*) override {
        char* data = state.uniformData()->data();
        if (state.isMatrixDirty()) std::memcpy(data, state.combinedMatrix().constData(), 64);
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            std::memcpy(data + 64, &opacity, 4);
        }
        const auto& v = static_cast<CoverMaterial*>(material)->values;
        std::memcpy(data + 72, &v, sizeof v);
        return true;
    }
    void updateSampledImage(RenderState& state, int, QSGTexture** texture, QSGMaterial* material, QSGMaterial*) override {
        QSGTexture* t = static_cast<CoverMaterial*>(material)->texture;
        t->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        *texture = t;
    }
};

QSGMaterialShader* CoverMaterial::createShader(QSGRendererInterface::RenderMode) const { return new CoverShader; }

/// Owns the texture made from the item's image. The material switches between the plain rounded fill (no image)
/// and the cover material.
class CoverNode : public QSGGeometryNode {
public:
    CoverNode() {
        setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4));
        geometry()->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
    }
    std::unique_ptr<QSGTexture> texture;
};

}  // namespace

RoundedImage::RoundedImage(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

void RoundedImage::setImage(const QImage& image) {
    if (image.cacheKey() == image_.cacheKey()) return;
    image_ = image;
    imageChanged_ = true;
    update();
}

void RoundedImage::setRadius(double radius) {
    radius_ = radius;
    update();
}

void RoundedImage::setFill(const QColor& fill) {
    fill_ = fill;
    update();
}

void RoundedImage::setReveal(double reveal) {
    if (reveal == reveal_) return;
    reveal_ = reveal;
    update();
}

QSGNode* RoundedImage::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    if (width() <= 0 || height() <= 0 || (image_.isNull() && fill_.alpha() == 0)) {
        delete old;
        return nullptr;
    }
    auto* node = static_cast<CoverNode*>(old);
    if (!node) {
        node = new CoverNode;
        imageChanged_ = true;
    }
    if (imageChanged_) {
        imageChanged_ = false;
        if (image_.isNull()) {
            node->setMaterial(new RoundedMaterial);
            node->texture.reset();
        } else {
            std::unique_ptr<QSGTexture> texture(window()->createTextureFromImage(image_));
            texture->setFiltering(QSGTexture::Linear);
            auto* material = new CoverMaterial;
            material->texture = texture.get();
            node->setMaterial(material);  // deletes the old material before the old texture goes
            node->texture = std::move(texture);
        }
    }
    setQuad(*node->geometry(), QRectF(-1, -1, width() + 2, height() + 2), QPointF(0, 0));

    const float w = static_cast<float>(width());
    const float h = static_cast<float>(height());
    if (node->texture) {
        auto& v = static_cast<CoverMaterial*>(node->material())->values;
        v.size[0] = w;
        v.size[1] = h;
        v.radius = static_cast<float>(radius_);
        v.reveal = static_cast<float>(reveal_);
        setPremultiplied(fill_, v.fill);
        // Crop the image to the item's aspect, centred (as Image does).
        const double scale = std::max(width() / image_.width(), height() / image_.height());
        const double shownW = width() / scale / image_.width();
        const double shownH = height() / scale / image_.height();
        v.source[0] = static_cast<float>((1 - shownW) / 2);
        v.source[1] = static_cast<float>((1 - shownH) / 2);
        v.source[2] = static_cast<float>(shownW);
        v.source[3] = static_cast<float>(shownH);
    } else {
        auto& v = static_cast<RoundedMaterial*>(node->material())->values;
        v.size[0] = w;
        v.size[1] = h;
        v.radius = static_cast<float>(radius_);
        setPremultiplied(fill_, v.fill);
    }
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return node;
}

}  // namespace apollo::ui
