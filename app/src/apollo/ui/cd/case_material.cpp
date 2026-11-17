// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/cd/case_material.hpp"

#include <QQuickWindow>
#include <QSGMaterialShader>
#include <QSGTexture>
#include <algorithm>
#include <cstring>

#include "apollo/ui/scene/quad.hpp"

namespace apollo::ui::cd {

namespace {

class CaseShader : public QSGMaterialShader {
public:
    CaseShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/shaders/cd_case.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/shaders/cd_case.frag.qsb"));
    }
    bool updateUniformData(RenderState& state, QSGMaterial* material, QSGMaterial*) override {
        char* data = state.uniformData()->data();
        if (state.isMatrixDirty()) std::memcpy(data, state.combinedMatrix().constData(), 64);
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            std::memcpy(data + 64, &opacity, 4);
        }
        const auto& v = static_cast<CaseMaterial*>(material)->values;
        std::memcpy(data + 72, &v, sizeof v);
        return true;
    }
    void updateSampledImage(RenderState& state, int, QSGTexture** texture, QSGMaterial* material, QSGMaterial*) override {
        QSGTexture* t = static_cast<CaseMaterial*>(material)->texture;
        t->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        *texture = t;
    }
};

}  // namespace

QSGMaterialType* CaseMaterial::type() const {
    static QSGMaterialType kind;
    return &kind;
}

QSGMaterialShader* CaseMaterial::createShader(QSGRendererInterface::RenderMode) const { return new CaseShader; }

int CaseMaterial::compare(const QSGMaterial* other) const {
    const auto* o = static_cast<const CaseMaterial*>(other);
    if (texture != o->texture) return texture < o->texture ? -1 : 1;
    return std::memcmp(&values, &o->values, sizeof values);
}

PaintNode::PaintNode(Paint paint) {
    setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4));
    geometry()->setDrawingMode(QSGGeometry::DrawTriangleStrip);
    setMaterial(new CaseMaterial);
    setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
    setPaint(paint);
}

void PaintNode::setArea(QSizeF size, double margin, QPointF origin) {
    // Local coordinates are the node's own, so a shifted area (the floor shadow) still reads item coordinates.
    const QRectF area(origin, size);
    setQuad(*geometry(), area.adjusted(-margin, -margin, margin, margin), QPointF());
    values().size[0] = static_cast<float>(size.width());
    values().size[1] = static_cast<float>(size.height());
    markDirty(QSGNode::DirtyGeometry);
}

CoverTexture::CoverTexture() = default;

CoverTexture::~CoverTexture() {
    delete texture_;
    delete blank_;
}

void CoverTexture::update(QQuickWindow* window, const QImage& image) {
    if (!blank_) {
        QImage pixel(1, 1, QImage::Format_ARGB32_Premultiplied);
        pixel.fill(Qt::transparent);
        blank_ = window->createTextureFromImage(pixel);
    }
    if (image.isNull()) {
        delete texture_;
        texture_ = nullptr;
        key_ = 0;
        return;
    }
    if (image.cacheKey() == key_) return;
    delete texture_;
    // Mipmapped: shelf cases and small discs show the cover far smaller than it was loaded.
    texture_ = window->createTextureFromImage(image, QQuickWindow::TextureHasMipmaps);
    texture_->setFiltering(QSGTexture::Linear);
    texture_->setMipmapFiltering(QSGTexture::Linear);
    key_ = image.cacheKey();
    imageSize_ = image.size();
}

void CoverTexture::apply(PaintNode& node) const {
    auto& v = node.values();
    node.material().texture = texture_ ? texture_ : blank_;
    v.extra[0] = texture_ ? 1 : 0;
    if (texture_ && !imageSize_.isEmpty()) {
        // The centred square, like the art's crop everywhere else.
        const double side = std::min(imageSize_.width(), imageSize_.height());
        v.source[0] = static_cast<float>((imageSize_.width() - side) / 2 / imageSize_.width());
        v.source[1] = static_cast<float>((imageSize_.height() - side) / 2 / imageSize_.height());
        v.source[2] = static_cast<float>(side / imageSize_.width());
        v.source[3] = static_cast<float>(side / imageSize_.height());
    } else {
        v.source[0] = v.source[1] = 0;
        v.source[2] = v.source[3] = 1;
    }
}

}  // namespace apollo::ui::cd
