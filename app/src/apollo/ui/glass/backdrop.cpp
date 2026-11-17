// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/glass/backdrop.hpp"

#include <QtQuick/private/qquickshadereffectsource_p.h>

namespace apollo::ui {

Backdrop::Backdrop(QQuickItem* source, QQuickItem* host) : source_(source), effect_(new QQuickShaderEffectSource(host)) {
    effect_->setSourceItem(source);
    effect_->setLive(true);
    effect_->setMipmap(true);
    effect_->setHideSource(false);
    effect_->setTextureMirroring(QQuickShaderEffectSource::NoMirroring);
    effect_->setVisible(false);
}

QSGTextureProvider* Backdrop::textureProvider() const { return effect_->textureProvider(); }

}  // namespace apollo::ui
