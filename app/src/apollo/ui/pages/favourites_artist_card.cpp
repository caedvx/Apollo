// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/favourites_artist_card.hpp"

#include <QFontMetricsF>
#include <algorithm>
#include <cmath>

#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

// BrowsePages DiscCard: glassCard(22) with 14 padding, 12 between the disc and the name.
constexpr double CARD_RADIUS = 22;
constexpr double CARD_PAD = 14;
constexpr double TEXT_GAP = 12;
/// The spindle hole, as a share of the disc's width.
constexpr double HOLE_SHARE = 0.12;

}  // namespace

FavouriteArtistCard::FavouriteArtistCard(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
    card_ = new RoundedRect(this);
    card_->setRadius(CARD_RADIUS);
    card_->setColor(colors::Glass);
    card_->setBorder(colors::white(0.07), 1);
    new HoverBackground(this, CARD_RADIUS);
    disc_ = new CoverImage(ui.covers, this);
    hole_ = new RoundedRect(this);
    hole_->setColor(colors::Bg);
    hole_->setBorder(colors::white(0.18), 1);
    name_ = new Text(QString(), type::body(), colors::OnBg, this);
    detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
}

void FavouriteArtistCard::setArtist(const Artist& artist) {
    artist_ = artist;
    disc_->setCover(artist.coverArt ? QString::fromStdString(*artist.coverArt) : QString());
    name_->setText(QString::fromStdString(artist.name));
    if (artist.albumCount) {
        detail_->setText(*artist.albumCount == 1 ? QStringLiteral("1 album") : QStringLiteral("%1 albums").arg(*artist.albumCount));
    } else {
        detail_->setText(QString());
    }
    layout();
}

double FavouriteArtistCard::heightFor(double width) {
    const double disc = std::max(0.0, width - 2 * CARD_PAD);
    return CARD_PAD + disc + TEXT_GAP + lineHeight(type::body()) + lineHeight(type::detail()) + CARD_PAD;
}

void FavouriteArtistCard::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void FavouriteArtistCard::layout() {
    card_->setSize(size());
    const double side = std::max(0.0, width() - 2 * CARD_PAD);
    disc_->setPosition(QPointF(CARD_PAD, CARD_PAD));
    disc_->setSize(QSizeF(side, side));
    disc_->setRadius(side / 2);
    const double hole = std::round(side * HOLE_SHARE);
    hole_->setSize(QSizeF(hole, hole));
    hole_->setRadius(hole / 2);
    hole_->setPosition(QPointF(CARD_PAD + (side - hole) / 2, CARD_PAD + (side - hole) / 2));

    // Name and album count centred under the disc (horizontalAlignment = CenterHorizontally).
    const double textY = CARD_PAD + side + TEXT_GAP;
    for (auto [text, y] : {std::pair{name_, textY}, std::pair{detail_, textY + lineHeight(type::body())}}) {
        const double w = std::min(text->implicitWidth(), side);
        text->setWidth(w);
        text->setPosition(QPointF(std::round(CARD_PAD + (side - w) / 2), y));
    }
}

}  // namespace apollo::ui
