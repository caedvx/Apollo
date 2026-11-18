// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/now_playing_case.hpp"

#include <QStringList>
#include <algorithm>

#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/shell/shared_elements.hpp"

namespace apollo::ui::player {

namespace {

// The case is 142 × 125 mm and the disc 120 mm across, 55 % of it showing past the case.
constexpr double CASE_ASPECT = 1.136;
constexpr double DISC_OF_HEIGHT = 0.96;
constexpr double DISC_SHOWING = 0.55;
constexpr double HEIGHT_OF_BOX = 0.92;
constexpr double MAX_HEIGHT = 520;
// The turned case reaches a little past its box.
constexpr double LAYER_BLEED = 0.1;

QString qs(const std::optional<std::string>& s) { return s ? QString::fromStdString(*s) : QString(); }

}  // namespace

Album albumOf(const Song& song) {
    return Album{.id = song.albumId.value_or(song.id), .name = song.album.value_or(song.title), .artist = song.artist,
                 .artistId = song.artistId, .coverArt = song.coverArt};
}

CaseAndDiscBoxes caseAndDiscLayout(QSizeF size) {
    const double h = std::max(0.0, std::min({size.height() * HEIGHT_OF_BOX,
                                             size.width() / (CASE_ASPECT + DISC_SHOWING * DISC_OF_HEIGHT), MAX_HEIGHT}));
    const double caseW = h * CASE_ASPECT;
    const double disc = h * DISC_OF_HEIGHT;
    const QPointF origin((size.width() - (caseW + disc * DISC_SHOWING)) / 2, (size.height() - h) / 2);
    return {QRectF(origin, QSizeF(caseW, h)),
            QRectF(origin + QPointF(caseW - disc * (1 - DISC_SHOWING), (h - disc) / 2), QSizeF(disc, disc))};
}

QString caseKey(const Song* song) {
    if (!song) return {};
    return QString::fromStdString(song->albumId.value_or(song->id));
}

CaseAndDisc::CaseAndDisc(UiContext& ui, bool playing, QQuickItem* parent) : QQuickItem(parent) {
    spin_ = new cd::DiscSpin(this, playing);
    // The disc first, so the case covers the part of it still inside.
    disc_ = new cd::Disc(ui, this);
    disc_->setSpin(spin_);
    case_ = new cd::JewelCase(ui, this);
    case_->setYaw(YAW);
    case_->setVisible(false);
    // The player bar's case and disc grow into these (Player shared "np-case" / "np-disc").
    shared::tag(disc_, QStringLiteral("np-disc"));
    shared::tag(case_, QStringLiteral("np-case"));
}

CaseAndDisc::~CaseAndDisc() = default;

void CaseAndDisc::setSong(const Song* song) {
    disc_->setCover(song ? qs(song->coverArt) : QString());
    QStringList print;
    if (song && song->album) print << qs(song->album);
    if (song && song->artist) print << qs(song->artist);
    disc_->setPrint(print.join(QStringLiteral(" · ")));
    case_->setVisible(song != nullptr);
    if (song) case_->setAlbum(albumOf(*song));
}

void CaseAndDisc::setPlaying(bool playing) { spin_->setPlaying(playing); }

void CaseAndDisc::setFade(double opacity) {
    fade_ = opacity;
    updateLayer();
}

void CaseAndDisc::setOneLayer(bool on) {
    oneLayer_ = on;
    updateLayer();
}

void CaseAndDisc::updateLayer() {
    const bool wanted = (oneLayer_ || fade_ < 1) && parentItem();
    if (!wanted) {
        layer_.reset();
        return;
    }
    if (!layer_) {
        // Drawn by a sibling: a layer can't sit inside what it draws.
        layer_ = std::make_unique<ItemLayer>(this, parentItem());
        layer_->setBleed(LAYER_BLEED);
    }
    layer_->view()->setZ(z());
    layer_->view()->setOpacity(fade_);
    layer_->place(QRectF(position(), size()));
}

void CaseAndDisc::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
    // The picture follows the pair as it slides.
    if (layer_) layer_->place(next);
}

void CaseAndDisc::layout() {
    const CaseAndDiscBoxes boxes = caseAndDiscLayout(size());
    case_->setPosition(boxes.jewelCase.topLeft());
    case_->setSize(boxes.jewelCase.size());
    disc_->setPosition(boxes.disc.topLeft());
    disc_->setSize(boxes.disc.size());
}

}  // namespace apollo::ui::player
