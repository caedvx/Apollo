// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/artist_case_tile.hpp"

#include <QFontMetricsF>
#include <QHoverEvent>
#include <algorithm>
#include <cmath>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/case_geometry.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/shell/shared_elements.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Library AlbumTile: the case rises 4 dp and turns (pointer − ½) × 14° while hovered; a 40 dp play button with a
// 22 dp icon sits 10 dp in from the case's bottom right; the title is 8 dp below the case.
constexpr double LIFT = 4;
constexpr double TILT = 14;
constexpr double PLAY_SIZE = 40;
constexpr double PLAY_ICON = 22;
constexpr double PLAY_INSET = 10;
constexpr double TEXT_GAP = 8;

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

double caseHeight(double width) { return width * cd::CASE_H / cd::CASE_W; }

}  // namespace

AlbumCaseTile::AlbumCaseTile(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
    lift_ = new QQuickItem(this);
    case_ = new cd::JewelCase(ui, lift_);
    case_->setSpine(cd::JewelCase::Spine::Hidden);

    play_ = new Pressable(lift_);
    auto* disc = new RoundedRect(play_);
    disc->setColor(colors::OnBg);
    disc->setRadius(PLAY_SIZE / 2);
    disc->setSize(QSizeF(PLAY_SIZE, PLAY_SIZE));
    auto* icon = new Icon(QStringLiteral("play_arrow"), colors::Bg, PLAY_ICON, play_);
    icon->setPosition(QPointF((PLAY_SIZE - PLAY_ICON) / 2, (PLAY_SIZE - PLAY_ICON) / 2));
    play_->setSize(QSizeF(PLAY_SIZE, PLAY_SIZE));
    play_->setOpacity(0);
    play_->setVisible(false);
    connect(play_, &Pressable::clicked, this, &AlbumCaseTile::playClicked);

    title_ = new Text(QString(), type::body(), colors::OnBg, this);
    detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);

    liftTween_ = new Tween(0, [this](double v) { lift_->setY(-LIFT * v); }, this);
    tilt_ = new Tween(0, [this](double v) { case_->setYaw(v); }, this);
    // The play button fades in quickly and rises from half its height (Library Reveal).
    playShown_ = new Tween(0, [this](double v) {
        play_->setOpacity(v);
        play_->setVisible(v > 0);
        layout();
    }, this);
    connect(this, &Pressable::hoveredChanged, this, [this](bool hovered) {
        liftTween_->to(hovered ? 1 : 0, motion::MOVE);
        playShown_->to(hovered ? 1 : 0, hovered ? motion::MOVE : motion::QUICK);
        aim();
    });
}

void AlbumCaseTile::setAlbum(const Album& album) {
    album_ = album;
    case_->setAlbum(album);
    // The case flies into the album page and back (Library AlbumTile, shared "case-<id>").
    shared::tag(case_, QStringLiteral("case-%1").arg(QString::fromStdString(album.id)));
    title_->setText(QString::fromStdString(album.name));
    QStringList parts;
    if (album.artist) parts << QString::fromStdString(*album.artist);
    if (album.year) parts << QString::number(*album.year);
    detail_->setText(parts.join(QStringLiteral(" · ")));
}

double AlbumCaseTile::heightFor(double width) {
    return caseHeight(width) + TEXT_GAP + lineHeight(type::body()) + lineHeight(type::detail());
}

double AlbumCaseTile::tiltFor(double share) { return (std::clamp(share, 0.0, 1.0) - 0.5) * TILT; }

void AlbumCaseTile::hoverMoveEvent(QHoverEvent* event) {
    if (width() > 0) pointer_ = event->position().x() / width();
    aim();
    ContextPressable::hoverMoveEvent(event);
}

void AlbumCaseTile::aim() {
    const double target = hovered() ? tiltFor(pointer_) : 0.0;
    if (target != tilt_->target()) tilt_->to(target, motion::MOVE);
}

void AlbumCaseTile::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void AlbumCaseTile::layout() {
    const double w = width();
    const double caseH = caseHeight(w);
    lift_->setSize(QSizeF(w, caseH));
    case_->setSize(QSizeF(w, caseH));
    const double rise = (1 - playShown_->value()) * PLAY_SIZE / 2;
    play_->setPosition(QPointF(w - PLAY_INSET - PLAY_SIZE, caseH - PLAY_INSET - PLAY_SIZE + rise));
    title_->setPosition(QPointF(0, caseH + TEXT_GAP));
    title_->setWidth(w);
    detail_->setPosition(QPointF(0, caseH + TEXT_GAP + lineHeight(type::body())));
    detail_->setWidth(w);
}

}  // namespace apollo::ui
