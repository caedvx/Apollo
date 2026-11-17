// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/bar_parts.hpp"

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui::player {

HoverArea::HoverArea(QQuickItem* parent) : Pressable(parent) {
    background_ = new RoundedRect(this);
    background_->setRadius(10);
    glow_ = new Tween(0, [this](double v) { background_->setColor(colors::white(v)); }, this);
    connect(this, &QQuickItem::widthChanged, background_, [this] { background_->setSize(size()); });
    connect(this, &QQuickItem::heightChanged, background_, [this] { background_->setSize(size()); });
    connect(this, &Pressable::hoveredChanged, this, [this](bool on) { glow_->to(on ? 0.06 : 0, motion::QUICK); });
}

MixOrb::MixOrb(QQuickItem* parent) : Pressable(parent) {
    setSize(QSizeF(SIZE, SIZE));
    auto* fill = new RoundedRect(this);
    fill->setColor(colors::OnBg);
    fill->setRadius(SIZE / 2);
    fill->setSize(size());
    auto* icon = new Icon(QStringLiteral("shuffle"), colors::Bg, 18, this);
    icon->setPosition(QPointF((SIZE - 18) / 2, (SIZE - 18) / 2));
}

RatingStars::RatingStars(QQuickItem* parent) : QQuickItem(parent) {
    setSize(QSizeF(STAR * 5, STAR));
    for (int i = 0; i < 5; ++i) {
        auto* star = new Pressable(this);
        star->setPosition(QPointF(i * STAR, 0));
        star->setSize(QSizeF(STAR, STAR));
        icons_[static_cast<std::size_t>(i)] = new Icon(QStringLiteral("star"), colors::white(0.16), STAR, star);
        const int n = i + 1;
        connect(star, &Pressable::hoveredChanged, this, [this, n](bool on) {
            if (on) hoverAt_ = n;
            else if (hoverAt_ == n) hoverAt_ = 0;
            paint();
        });
        connect(star, &Pressable::clicked, this, [this, n] { emit rated(rating_ == n ? 0 : n); });
        stars_[static_cast<std::size_t>(i)] = star;
    }
    paint();
}

void RatingStars::setRating(int rating) {
    rating_ = rating;
    paint();
}

void RatingStars::paint() {
    for (int i = 0; i < 5; ++i) {
        const int n = i + 1;
        const bool on = hoverAt_ > 0 ? n <= hoverAt_ : n <= rating_;
        icons_[static_cast<std::size_t>(i)]->setColor(on ? colors::OnBg : colors::white(0.16));
    }
}

}  // namespace apollo::ui::player
