// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/liquid_selector.hpp"

#include <algorithm>
#include <cmath>

#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

Span dropSpan(Span from, Span to, double lead, double trail) {
    const bool forward = to.start >= from.start;
    return {
        from.start + (to.start - from.start) * (forward ? trail : lead),
        from.end + (to.end - from.end) * (forward ? lead : trail),
    };
}

DropShape dropShape(const QRectF& target, double start, double end, bool vertical, bool liquid) {
    const double rest = vertical ? target.height() : target.width();
    const double s = std::min(start, end);
    const double e = std::max({start, end, s + rest * 0.5});
    const double thin = liquid && e > s ? std::sqrt(std::clamp(rest / (e - s), 0.62, 1.0)) : 1.0;
    const double crossStart = vertical ? target.left() : target.top();
    const double crossSize = vertical ? target.width() : target.height();
    const double size = crossSize * thin;
    const double c = crossStart + (crossSize - size) / 2;
    const double radius = vertical ? std::min(size, 44.0) * 0.3 : size / 2;
    const QRectF box = vertical ? QRectF(c, s, size, e - s) : QRectF(s, c, e - s, size);
    return {box, radius};
}

namespace {
Span along(const QRectF& r, bool vertical) {
    return vertical ? Span{r.top(), r.bottom()} : Span{r.left(), r.right()};
}

QColor withAlpha(QColor color, double factor) {
    color.setAlphaF(static_cast<float>(color.alphaF() * factor));
    return color;
}
}  // namespace

LiquidSelector::LiquidSelector(GlassPrefs& prefs, bool vertical, const QColor& color, QQuickItem* parent)
    : QQuickItem(parent), prefs_(prefs), vertical_(vertical), color_(color) {
    auto redraw = [this](double) { polish(); };
    start_ = new Spring(0, springs::trail(false, false), redraw, this);
    end_ = new Spring(0, springs::lead(false, false), redraw, this);
    flat_ = new RoundedRect(this);
    flat_->setColor(color_);
    for (int i = 0; i < BANDS; ++i) {
        bands_[i] = new QQuickItem(this);
        bands_[i]->setClip(true);
        bandFills_[i] = new RoundedRect(bands_[i]);
        bandGloss_[i] = new RoundedRect(bands_[i]);
    }
    connect(&prefs_, &GlassPrefs::changed, this, [this] { move(); });
    polish();
}

void LiquidSelector::setTarget(std::optional<QRectF> target) {
    if (target == target_) return;
    target_ = target;
    move();
}

std::optional<Span> LiquidSelector::edges() const {
    if (!placed_) return std::nullopt;
    return Span{start_->value(), end_->value()};
}

void LiquidSelector::move() {
    polish();
    if (!target_) return;
    const Span to = along(*target_, vertical_);
    if (!placed_ || prefs_.reduceMotion()) {
        start_->jump(to.start);
        end_->jump(to.end);
        placed_ = true;
        return;
    }
    // The edge on the side it travels toward leads; the other trails, so the drop stretches and then gathers.
    const bool forward = to.start >= start_->value();
    Spring* leading = forward ? end_ : start_;
    Spring* trailing = forward ? start_ : end_;
    leading->setSpec(springs::lead(prefs_.liquid(), prefs_.frosted()));
    trailing->setSpec(springs::trail(prefs_.liquid(), prefs_.frosted()));
    start_->to(to.start);
    end_->to(to.end);
}

void LiquidSelector::updatePolish() {
    const bool shown = target_ && placed_;
    const bool liquid = prefs_.liquid();
    flat_->setVisible(shown && !liquid);
    for (QQuickItem* band : bands_) band->setVisible(shown && liquid);
    if (!shown) return;

    const DropShape drop = dropShape(*target_, start_->value(), end_->value(), vertical_, liquid);
    if (!liquid) {
        flat_->setPosition(drop.box.topLeft());
        flat_->setSize(drop.box.size());
        flat_->setRadius(drop.radius);
        return;
    }
    // A glossy drop: lit from the top, a little deeper below (alpha to 0.78), with a bright catch along its upper
    // edge (white 0.55 fading out by half way down).
    const double h = drop.box.height() / BANDS;
    for (int i = 0; i < BANDS; ++i) {
        const double t = (i + 0.5) / BANDS;
        bands_[i]->setPosition(QPointF(drop.box.x(), drop.box.y() + i * h));
        bands_[i]->setSize(QSizeF(drop.box.width(), h));
        for (RoundedRect* layer : {bandFills_[i], bandGloss_[i]}) {
            layer->setPosition(QPointF(0, -i * h));
            layer->setSize(drop.box.size());
            layer->setRadius(drop.radius);
        }
        bandFills_[i]->setColor(withAlpha(color_, 1 - 0.22 * t));
        bandGloss_[i]->setBorder(colors::white(0.55 * std::max(0.0, 1 - t / 0.5)), 1.2);
    }
}

}  // namespace apollo::ui
