// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QImage>
#include <QRectF>
#include <QSGGeometryNode>
#include <QSGMaterial>

class QQuickWindow;
class QSGTexture;

namespace apollo::ui::cd {

/// Which part shaders/cd_case.frag paints (its `kind` uniform).
enum class Paint {
    None = 0,
    Front = 1,
    SpineBase = 2,
    SpineOver = 3,
    Edge = 4,
    Tray = 5,
    LidInside = 6,
    LidEdge = 7,
    Shade = 8,
    DiscBase = 9,
    DiscOver = 10,
    Reflection = 11,
    FloorShadow = 12,
};

/// The CD world's one material: every face, the disc and the floor are drawn by shaders/cd_case.* with the cover as
/// its texture. Not batchable with other nodes in practice, since faces sit under perspective matrices.
class CaseMaterial : public QSGMaterial {
public:
    CaseMaterial() { setFlag(Blending); }
    QSGMaterialType* type() const override;
    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override;
    int compare(const QSGMaterial* other) const override;

    /// Never null once drawn: the cover, or a 1×1 stand-in when there is none.
    QSGTexture* texture = nullptr;

    // The shader's uniform block after the matrix and opacity (std140 offsets in comments).
    struct Values {
        float size[2];    // 72
        float kind;       // 80
        float unit;       // 84
        float stageFade[2];  // 88: the stage's width and its edge fade (0: no fade), in item pixels
        float params[4];  // 96
        float extra[4];   // 112
        float source[4];  // 128
        float fadeY[4];   // 144
        float fadeW[4];   // 160
        float fadeX[4];   // 176: the face→item map's x row, for the edge fade (its w row is fadeW's)
    } values{};
};

/// A quad over a part's drawing space (0,0)–`size`, grown by `margin` on every side so the shader can smooth the
/// edge, painted with a CaseMaterial.
class PaintNode : public QSGGeometryNode {
public:
    explicit PaintNode(Paint paint);

    CaseMaterial& material() { return *static_cast<CaseMaterial*>(QSGGeometryNode::material()); }
    CaseMaterial::Values& values() { return material().values; }
    void setPaint(Paint paint) { values().kind = static_cast<float>(paint); }
    /// Sets the drawing space; `origin` moves the quad without moving the coordinates the shader sees (the floor
    /// shadow draws in item coordinates).
    void setArea(QSizeF size, double margin, QPointF origin = {});
};

/// The cover as a mipmapped texture for one case or disc, plus the stand-in used without art. Lives on the render
/// thread; `update` makes a new texture only when the image itself changed.
class CoverTexture {
public:
    CoverTexture();
    ~CoverTexture();
    CoverTexture(const CoverTexture&) = delete;
    CoverTexture& operator=(const CoverTexture&) = delete;

    void update(QQuickWindow* window, const QImage& image);
    /// Points a node's material at the texture and fills in its crop (the centred square) and `extra.x`.
    void apply(PaintNode& node) const;

private:
    QSGTexture* texture_ = nullptr;
    QSGTexture* blank_ = nullptr;
    qint64 key_ = 0;
    QSizeF imageSize_;
};

}  // namespace apollo::ui::cd
