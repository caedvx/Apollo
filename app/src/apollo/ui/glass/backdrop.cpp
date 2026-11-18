// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/glass/backdrop.hpp"

#include <QQuickWindow>
#include <QtQuick/private/qquickshadereffectsource_p.h>
#include <algorithm>
#include <cmath>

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

namespace {
// Big enough for any case on screen, small enough for every GPU.
constexpr int MAX_TEXTURE = 4096;
}  // namespace

ItemLayer::ItemLayer(QQuickItem* source, QQuickItem* host, bool drawn) : effect_(new QQuickShaderEffectSource(host)) {
    effect_->setLive(true);
    effect_->setHideSource(true);
    // Mip levels keep a large picture smooth when it is drawn small.
    effect_->setMipmap(drawn);
    effect_->setVisible(drawn);
    effect_->setSourceItem(source);
}

ItemLayer::~ItemLayer() {
    // The host may have taken the view down with it already.
    delete effect_.data();
}

void ItemLayer::setSource(QQuickItem* source) {
    if (effect_) effect_->setSourceItem(source);
}

QQuickItem* ItemLayer::source() const { return effect_ ? effect_->sourceItem() : nullptr; }

QQuickItem* ItemLayer::view() const { return effect_.data(); }

void ItemLayer::setBleed(double share) { bleed_ = share; }

void ItemLayer::setLargest(QSizeF largest) { largest_ = largest; }

void ItemLayer::place(const QRectF& box) {
    QQuickItem* source = this->source();
    if (!effect_ || !source || source->width() <= 0 || source->height() <= 0) return;
    const QSizeF own = source->size();
    // Scaled to fit inside the box, keeping its shape: what the source would draw if it were laid out there.
    const double scale = std::min(box.width() / own.width(), box.height() / own.height());
    const QSizeF fitted = own * scale;
    const QPointF at = box.center() - QPointF(fitted.width() / 2, fitted.height() / 2);
    effect_->setSourceRect(QRectF(-own.width() * bleed_, -own.height() * bleed_, own.width() * (1 + 2 * bleed_),
                                  own.height() * (1 + 2 * bleed_)));
    effect_->setPosition(at - QPointF(fitted.width() * bleed_, fitted.height() * bleed_));
    effect_->setSize(fitted * (1 + 2 * bleed_));

    const double dpr = effect_->window() ? effect_->window()->effectiveDevicePixelRatio() : 1.0;
    const double largest = std::min(largest_.width() / own.width(), largest_.height() / own.height());
    const double pixelsPerPoint = std::max(1.0, largest) * dpr;
    auto pixels = [&](double side) {
        return std::clamp(static_cast<int>(std::ceil(side * (1 + 2 * bleed_) * pixelsPerPoint)), 1, MAX_TEXTURE);
    };
    effect_->setTextureSize(QSize(pixels(own.width()), pixels(own.height())));
}

}  // namespace apollo::ui
