// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/rounded_material.hpp"

#include <QSGMaterialShader>
#include <cstring>

namespace apollo::ui {

namespace {

class RoundedShader : public QSGMaterialShader {
public:
    RoundedShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/shaders/rounded.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/shaders/rounded.frag.qsb"));
    }
    bool updateUniformData(RenderState& state, QSGMaterial* material, QSGMaterial*) override {
        char* data = state.uniformData()->data();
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

}  // namespace

QSGMaterialType* RoundedMaterial::type() const {
    static QSGMaterialType kind;
    return &kind;
}

QSGMaterialShader* RoundedMaterial::createShader(QSGRendererInterface::RenderMode) const { return new RoundedShader; }

int RoundedMaterial::compare(const QSGMaterial* other) const {
    return std::memcmp(&values, &static_cast<const RoundedMaterial*>(other)->values, sizeof values);
}

void setPremultiplied(const QColor& c, float out[4]) {
    const float a = c.alphaF();
    out[0] = c.redF() * a;
    out[1] = c.greenF() * a;
    out[2] = c.blueF() * a;
    out[3] = a;
}

}  // namespace apollo::ui
