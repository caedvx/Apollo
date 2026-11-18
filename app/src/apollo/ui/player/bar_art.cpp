// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/bar_art.hpp"

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/player/now_playing_case.hpp"
#include "apollo/ui/shell/shared_elements.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui::player {

namespace {
// Player: the disc 46 px across at (30, 4), the case 58 × 54 over it.
constexpr double DISC = 46;
const QPointF DISC_AT(30, 4);
const QSizeF CASE_BOX(58, 54);
}  // namespace

BarArt::BarArt(UiContext& ui, QQuickItem* parent) : QQuickItem(parent) {
    setSize(QSizeF(WIDTH, HEIGHT));
    spin_ = new cd::DiscSpin(this);
    // The disc first, so the case covers the part of it still inside.
    disc_ = new cd::Disc(ui, this);
    disc_->setSpin(spin_);
    disc_->setPosition(DISC_AT);
    disc_->setSize(QSizeF(DISC, DISC));
    case_ = new cd::JewelCase(ui, this);
    case_->setSize(CASE_BOX);
    shared::tag(disc_, QStringLiteral("np-disc"));
    shared::tag(case_, QStringLiteral("np-case"));
    fade_ = new Tween(1, [this](double v) { setOpacity(v); }, this);
}

void BarArt::setSong(const Song* song) {
    disc_->setCover(song && song->coverArt ? QString::fromStdString(*song->coverArt) : QString());
    if (song) case_->setAlbum(albumOf(*song));
}

void BarArt::setPlaying(bool playing) { spin_->setPlaying(playing); }

void BarArt::setShown(bool shown, bool animate) {
    if (animate) fade_->to(shown ? 1 : 0, motion::QUICK);
    else fade_->jump(shown ? 1 : 0);
}

}  // namespace apollo::ui::player
