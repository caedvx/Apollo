// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/ambient/ambient_cover.hpp"

#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <vector>

#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/ambient/blur.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/scene/image.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Ambient: the server's 300 px cover, cropped to fill, scaled 1.35 (hides the blur's soft edges), crossfading
// over 900 ms on the house curve.
constexpr int SOURCE_PX = 300;
constexpr double SCALE = 1.35;
constexpr int CROSSFADE_MS = 900;
/// A resize re-blurs once it settles, and only when the blur changed by more than this fraction.
constexpr int REBLUR_DEBOUNCE_MS = 120;
constexpr double REBLUR_CHANGE = 0.1;

/// One cover in the crossfade: the blurred picture, fading in while current and out once replaced.
class Layer : public Image {
public:
    using Image::Image;
    QString cover;
    QImage source;
    double sigma = 0;  // what the shown picture was blurred with; 0 before the first blur
    int generation = 0;
    Tween* fade = nullptr;
};

}  // namespace

struct AmbientCover::State {
    AmbientCover& item;
    UiContext& ui;
    double blur;
    RoundedRect* shade = nullptr;
    QString cover;
    std::vector<Layer*> layers;  // oldest first, so the newest draws on top
    QTimer reblur;
    // Last, so blurs in flight finish before the rest goes away.
    services::Executor worker{1};

    double sigmaFor(const Layer& layer) const {
        const double dpr = item.window() ? item.window()->effectiveDevicePixelRatio() : 1.0;
        return blur::sourceSigma(item.size(), layer.source.size(), blur, dpr);
    }

    void startBlur(Layer* layer) {
        if (layer->source.isNull() || item.width() <= 0 || item.height() <= 0) return;
        layer->sigma = sigmaFor(*layer);
        const int generation = ++layer->generation;
        worker.post([this, target = QPointer<Layer>(layer), source = layer->source, sigma = layer->sigma, generation] {
            QImage blurred = blur::gaussian(source, sigma);
            QMetaObject::invokeMethod(&item, [target, generation, blurred] {
                if (target && target->generation == generation) target->setImage(blurred);
            }, Qt::QueuedConnection);
        });
    }

    void fetch(Layer* layer) {
        QImage image = ui.covers.get(layer->cover, SOURCE_PX);
        if (image.isNull()) return;  // loaded() brings it
        layer->source = image;
        startBlur(layer);
    }

    void drop(Layer* layer) {
        auto it = std::ranges::find(layers, layer);
        if (it == layers.end()) return;
        layers.erase(it);
        layer->setParentItem(nullptr);
        layer->deleteLater();
    }

    void reblurChanged() {
        for (Layer* layer : layers) {
            if (layer->source.isNull()) continue;
            const double sigma = sigmaFor(*layer);
            if (layer->sigma <= 0 || std::abs(sigma - layer->sigma) > REBLUR_CHANGE * layer->sigma) startBlur(layer);
        }
    }
};

AmbientCover::AmbientCover(UiContext& ui, double dim, double blur, QQuickItem* parent)
    : QQuickItem(parent), state_(std::make_unique<State>(*this, ui, blur)) {
    setClip(true);
    State& s = *state_;
    s.shade = new RoundedRect(this);
    QColor shade = colors::Bg;
    shade.setAlphaF(static_cast<float>(dim));
    s.shade->setColor(shade);
    s.reblur.setSingleShot(true);
    s.reblur.setInterval(REBLUR_DEBOUNCE_MS);
    connect(&s.reblur, &QTimer::timeout, this, [this] { state_->reblurChanged(); });
    connect(&ui.covers, &CoverLoader::loaded, this, [this](const QString& coverArt) {
        for (Layer* layer : state_->layers) {
            if (layer->cover == coverArt && layer->source.isNull()) state_->fetch(layer);
        }
    });
}

AmbientCover::~AmbientCover() = default;

void AmbientCover::setCover(const QString& coverArt) {
    State& s = *state_;
    if (coverArt == s.cover) return;
    s.cover = coverArt;
    for (Layer* layer : s.layers) {
        layer->fade->to(0, CROSSFADE_MS);
        // Tween has no "finished"; its callback can't tell either (a retarget briefly reports the end value), so
        // look once the fade is over.
        QTimer::singleShot(motion::ms(CROSSFADE_MS) + 50, layer, [this, layer] {
            if (layer->fade->target() <= 0 && layer->fade->value() < 0.001) state_->drop(layer);
        });
    }
    if (coverArt.isEmpty()) return;

    auto* layer = new Layer(this);
    layer->cover = coverArt;
    layer->setSize(size());
    layer->setScale(SCALE);  // about the centre: QQuickItem's default transform origin
    layer->setOpacity(0);
    layer->stackBefore(s.shade);
    layer->fade = new Tween(0, [layer](double v) { layer->setOpacity(v); }, layer);
    s.layers.push_back(layer);
    layer->fade->to(1, CROSSFADE_MS);
    s.fetch(layer);
}

void AmbientCover::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    State& s = *state_;
    s.shade->setSize(next.size());
    for (Layer* layer : s.layers) layer->setSize(next.size());
    if (next.size() == previous.size()) return;
    // The first blur goes at once; resizes wait until they settle.
    bool unblurred = false;
    for (Layer* layer : s.layers) unblurred = unblurred || (layer->sigma <= 0 && !layer->source.isNull());
    if (unblurred) s.reblurChanged();
    else s.reblur.start();
}

}  // namespace apollo::ui
