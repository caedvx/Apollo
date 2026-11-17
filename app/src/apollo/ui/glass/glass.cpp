// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/glass/glass.hpp"

#include <QSGDynamicTexture>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGTextureProvider>
#include <rhi/qrhi.h>
#include <QPointer>
#include <algorithm>
#include <cstring>

#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/scene/quad.hpp"
#include "apollo/ui/scene/rounded_material.hpp"

namespace apollo::ui {

Lens lenses::panel(GlassStyle style) {
    switch (style) {
        // Enough frost that text scrolling under the glass blurs past reading; shapes and colour still come through.
        case GlassStyle::Liquid: return {.bevel = 24, .depth = 18, .chroma = 0.14, .dim = 0.48, .shine = 1, .frost = 5, .shadow = 26};
        case GlassStyle::Balanced: return {.bevel = 16, .depth = 10, .chroma = 0.07, .dim = 0.50, .shine = 0.75, .frost = 11, .shadow = 18};
        case GlassStyle::Frosted: return {.bevel = 10, .depth = 5, .chroma = 0, .dim = 0.42, .shine = 0.45, .frost = 22, .shadow = 12};
    }
    return {};
}

Lens lenses::dense(Lens lens) {
    lens.dim = std::min(lens.dim + 0.14, 0.7);
    lens.frost *= 3;
    return lens;
}

Lens lenses::card() {
    return {.bevel = 12, .depth = 8, .chroma = 0.12, .dim = 0.24, .shine = 0.7, .frost = 3, .shadow = 10, .lift = 0.03, .rimDim = 1};
}

Lens lenses::orb() {
    return {.bevel = 64, .depth = 10, .chroma = 0.2, .dim = 0.12, .shine = 1.25, .frost = 6, .shadow = 8, .zoom = 1.3, .lift = 0.16, .gloss = 0.22};
}

Lens lensFor(GlassKind kind, GlassStyle style) {
    switch (kind) {
        case GlassKind::Panel: return lenses::panel(style);
        case GlassKind::DensePanel: return lenses::dense(lenses::panel(style));
        case GlassKind::Card: return lenses::card();
        case GlassKind::Orb: return lenses::orb();
    }
    return lenses::panel(style);
}

namespace {

constexpr float MARGIN = 1;
/// Shadow strength and how far it drops below the glass, as a fraction of the lens's shadow size.
constexpr double SHADOW_ALPHA = 0.45;
constexpr double SHADOW_DROP = 0.3;

class GlassMaterial : public QSGMaterial {
public:
    GlassMaterial() { setFlag(Blending); }
    QSGMaterialType* type() const override {
        static QSGMaterialType kind;
        return &kind;
    }
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override;
    int compare(const QSGMaterial* other) const override { return this == other ? 0 : (this < other ? -1 : 1); }

    // The shader's uniform block after the matrix and opacity, from std140 offset 68.
    struct Values {
        float margin;
        float size[2];
        float radius, bevel, depth, chroma, dim, shine, zoom, lift, gloss, rimDim, frost;
        float pad;
        float origin[2];
        float backdropSize[2];
        float flipY;
    } values{};
    QPointer<QSGTexture> texture;
};

class GlassShader : public QSGMaterialShader {
public:
    GlassShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/shaders/glass.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/shaders/glass.frag.qsb"));
    }
    bool updateUniformData(RenderState& state, QSGMaterial* material, QSGMaterial*) override {
        char* data = state.uniformData()->data();
        if (state.isMatrixDirty()) std::memcpy(data, state.combinedMatrix().constData(), 64);
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            std::memcpy(data + 64, &opacity, 4);
        }
        auto& v = static_cast<GlassMaterial*>(material)->values;
        // OpenGL keeps rendered textures bottom-up; Vulkan and Metal top-down.
        v.flipY = state.rhi()->isYUpInFramebuffer() ? 1 : 0;
        std::memcpy(data + 68, &v, sizeof v);
        return true;
    }
    void updateSampledImage(RenderState& state, int binding, QSGTexture** texture, QSGMaterial* material,
                            QSGMaterial*) override {
        if (binding != 1) return;
        QSGTexture* t = static_cast<GlassMaterial*>(material)->texture;
        if (t) t->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        *texture = t;
    }
};

QSGMaterialShader* GlassMaterial::createShader(QSGRendererInterface::RenderMode) const { return new GlassShader; }

/// Redraws the backdrop texture before the frame is drawn, like Qt's own ShaderEffect does.
class GlassNode : public QSGGeometryNode {
public:
    GlassNode() {
        setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4));
        geometry()->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        setMaterial(new GlassMaterial);
        setFlags(OwnsGeometry | OwnsMaterial | UsePreprocess);
    }
    void preprocess() override {
        if (auto* dynamic = qobject_cast<QSGDynamicTexture*>(material()->texture.data())) dynamic->updateTexture();
    }
    GlassMaterial* material() const { return static_cast<GlassMaterial*>(QSGGeometryNode::material()); }
};

}  // namespace

Glass::Glass(Backdrop& backdrop, GlassPrefs& prefs, GlassKind kind, double radius, QQuickItem* parent)
    : QQuickItem(parent), backdrop_(backdrop), prefs_(prefs), kind_(kind), radius_(radius) {
    setFlag(ItemHasContents);
    connect(&prefs_, &GlassPrefs::changed, this, &QQuickItem::update);
}

void Glass::setKind(GlassKind kind) {
    kind_ = kind;
    update();
}

void Glass::setRadius(double radius) {
    radius_ = radius;
    update();
}

void Glass::setPill(bool pill) {
    pill_ = pill;
    update();
}

double Glass::radius() const { return pill_ ? std::min(width(), height()) / 2 : radius_; }

void Glass::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    update();
}

QSGNode* Glass::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    // A plain container: the shadow first so the glass draws over it.
    QSGNode* root = old;
    if (!root) {
        root = new QSGNode;
        auto* shadow = new QSGGeometryNode;
        shadow->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4));
        shadow->geometry()->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        shadow->setMaterial(new RoundedMaterial);
        shadow->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        root->appendChildNode(shadow);
        root->appendChildNode(new GlassNode);
    }
    const Lens lens = lensFor(kind_, prefs_.style());
    const double r = radius();

    auto* shadow = static_cast<QSGGeometryNode*>(root->firstChild());
    const double blur = lens.shadow * 0.5;
    const QPointF drop(0, lens.shadow * SHADOW_DROP);
    setQuad(*shadow->geometry(), QRectF(-blur, -blur, width() + 2 * blur, height() + 2 * blur).translated(drop), drop);
    auto& sv = static_cast<RoundedMaterial*>(shadow->material())->values;
    sv.size[0] = static_cast<float>(width());
    sv.size[1] = static_cast<float>(height());
    sv.radius = static_cast<float>(r);
    sv.blur = static_cast<float>(blur);
    setPremultiplied(QColor::fromRgbF(0, 0, 0, static_cast<float>(lens.shadow > 0 ? SHADOW_ALPHA : 0)), sv.fill);
    shadow->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);

    auto* node = static_cast<GlassNode*>(root->lastChild());
    QSGTextureProvider* provider = backdrop_.textureProvider();
    QSGTexture* texture = provider ? provider->texture() : nullptr;
    if (texture) {
        texture->setFiltering(QSGTexture::Linear);
        texture->setMipmapFiltering(QSGTexture::Linear);
        texture->setHorizontalWrapMode(QSGTexture::ClampToEdge);
        texture->setVerticalWrapMode(QSGTexture::ClampToEdge);
    }
    GlassMaterial* m = node->material();
    m->texture = texture;

    setQuad(*node->geometry(), QRectF(-MARGIN, -MARGIN, width() + 2 * MARGIN, height() + 2 * MARGIN), QPointF(-MARGIN, -MARGIN));
    auto& v = m->values;
    const QPointF origin = mapToItem(backdrop_.source(), QPointF(0, 0));
    v.margin = MARGIN;
    v.size[0] = static_cast<float>(width());
    v.size[1] = static_cast<float>(height());
    v.radius = static_cast<float>(r);
    v.bevel = static_cast<float>(lens.bevel);
    v.depth = static_cast<float>(lens.depth);
    v.chroma = static_cast<float>(lens.chroma);
    v.dim = static_cast<float>(lens.dim);
    v.shine = static_cast<float>(lens.shine);
    v.zoom = static_cast<float>(lens.zoom);
    v.lift = static_cast<float>(lens.lift);
    v.gloss = static_cast<float>(lens.gloss);
    v.rimDim = static_cast<float>(lens.rimDim);
    v.frost = static_cast<float>(lens.frost);
    v.origin[0] = static_cast<float>(origin.x());
    v.origin[1] = static_cast<float>(origin.y());
    v.backdropSize[0] = static_cast<float>(backdrop_.source()->width());
    v.backdropSize[1] = static_cast<float>(backdrop_.source()->height());
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return root;
}

}  // namespace apollo::ui
