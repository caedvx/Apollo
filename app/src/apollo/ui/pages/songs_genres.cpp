// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/songs_genres.hpp"

#include <QFontMetricsF>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {
// Library Chip: 13 x 6 padding, 1 px OutlineStrong border, detail text in medium weight; SongsPage GenreChips:
// 8 px apart.
constexpr double PAD_X = 13;
constexpr double PAD_Y = 6;
constexpr double SPACING = 8;

QFont chipFont() {
    QFont font = type::detail();
    font.setWeight(QFont::Medium);
    return font;
}

double chipHeight() { return std::ceil(QFontMetricsF(chipFont()).height()) + 2 * PAD_Y; }
}  // namespace

/// One pill. Unselected it is outlined and lights on hover; selected it is filled white with black text.
class GenreChips::Chip : public Pressable {
public:
    Chip(const QString& genre, const QString& label, QQuickItem* parent) : Pressable(parent), genre(genre) {
        setObjectName(QStringLiteral("genre:") + genre);
        background_ = new RoundedRect(this);
        hover_ = new HoverBackground(this, 0);
        label_ = new Text(label, chipFont(), colors::OnBg, this);
        const double h = chipHeight();
        setSize(QSizeF(std::ceil(label_->implicitWidth()) + 2 * PAD_X, h));
        background_->setSize(size());
        background_->setRadius(h / 2);
        hover_->setRadius(h / 2);
        label_->setPosition(QPointF(PAD_X, PAD_Y));
    }

    void setSelected(bool selected) {
        background_->setColor(selected ? colors::OnBg : Qt::transparent);
        background_->setBorder(selected ? Qt::transparent : colors::OutlineStrong, 1);
        hover_->setVisible(!selected);
        label_->setColor(selected ? colors::Bg : colors::OnBg);
    }

    const QString genre;

private:
    RoundedRect* background_;
    HoverBackground* hover_;
    Text* label_;
};

GenreChips::GenreChips(const std::vector<Genre>& genres, const QString& selected, QQuickItem* parent)
    : QQuickItem(parent), row_(new QQuickItem(this)) {
    setClip(true);
    auto add = [this](const QString& genre, const QString& label) {
        auto* chip = new Chip(genre, label, row_);
        chip->setX(rowWidth_ > 0 ? rowWidth_ + SPACING : 0);
        rowWidth_ = chip->x() + chip->width();
        connect(chip, &Pressable::clicked, this, [this, genre] { emit picked(genre); });
        chips_.push_back(chip);
    };
    add(QString(), QStringLiteral("All"));
    for (const Genre& g : genres) {
        const QString name = QString::fromStdString(g.name);
        add(name, QStringLiteral("%1 · %2").arg(name).arg(g.songCount));
    }
    row_->setSize(QSizeF(rowWidth_, chipHeight()));
    setImplicitHeight(chipHeight());
    setSelected(selected);
}

void GenreChips::setSelected(const QString& genre) {
    for (Chip* chip : chips_) chip->setSelected(chip->genre == genre);
}

Pressable* GenreChips::chip(const QString& genre) const {
    for (Chip* chip : chips_) {
        if (chip->genre == genre) return chip;
    }
    return nullptr;
}

void GenreChips::scrollTo(double offset) {
    offset_ = std::clamp(offset, 0.0, std::max(0.0, rowWidth_ - width()));
    row_->setX(-offset_);
}

void GenreChips::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) scrollTo(offset_);
}

void GenreChips::wheelEvent(QWheelEvent* event) {
    if (rowWidth_ <= width()) {
        event->ignore();
        return;
    }
    // Sideways when the device has a sideways axis, otherwise the plain wheel turns the row.
    const QPoint pixels = event->pixelDelta();
    if (!pixels.isNull() && event->phase() != Qt::NoScrollPhase) {
        scrollTo(offset_ - (pixels.x() != 0 ? pixels.x() : pixels.y()));
    } else {
        const QPoint angle = event->angleDelta();
        const double notches = (angle.x() != 0 ? angle.x() : angle.y()) / 120.0;
        scrollTo(offset_ - notches * ScrollView::WHEEL_STEP);
    }
    event->accept();
}

}  // namespace apollo::ui
