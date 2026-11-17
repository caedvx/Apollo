// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/home_chips.hpp"

#include <QFontMetricsF>
#include <algorithm>
#include <cmath>

#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/liquid_selector.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {
// Library Chip: 13 x 6 padding, 1 px OutlineStrong border, detail text in medium weight; 8 px apart.
constexpr double PAD_X = 13;
constexpr double PAD_Y = 6;
constexpr double SPACING = 8;
constexpr double BOTTOM = 8;

QFont chipFont() {
    QFont font = type::detail();
    font.setWeight(QFont::Medium);
    return font;
}
}  // namespace

/// One pill. Unselected it is outlined and lights on hover; selected it lets the selector's white show through and
/// turns its text black.
class HomeChips::Chip : public Pressable {
public:
    Chip(HomeSort sort, QQuickItem* parent) : Pressable(parent), sort(sort) {
        border_ = new RoundedRect(this);
        hover_ = new HoverBackground(this, 0);
        label_ = new Text(home_sort::label(sort), chipFont(), colors::OnBg, this);
        const double h = std::ceil(QFontMetricsF(chipFont()).height()) + 2 * PAD_Y;
        setSize(QSizeF(std::ceil(label_->implicitWidth()) + 2 * PAD_X, h));
        border_->setSize(size());
        border_->setRadius(h / 2);
        hover_->setRadius(h / 2);
        label_->setPosition(QPointF(PAD_X, PAD_Y));
    }

    void setSelected(bool selected) {
        border_->setBorder(selected ? Qt::transparent : colors::OutlineStrong, 1);
        hover_->setVisible(!selected);
        label_->setColor(selected ? colors::Bg : colors::OnBg);
    }

    const HomeSort sort;

private:
    RoundedRect* border_;
    HoverBackground* hover_;
    Text* label_;
};

HomeChips::HomeChips(UiContext& ui, HomeSort selected, QQuickItem* parent)
    : QQuickItem(parent), selected_(selected), selector_(new LiquidSelector(ui.glass, false, colors::OnBg, this)) {
    for (HomeSort sort : HOME_SORTS) {
        auto* chip = new Chip(sort, this);
        connect(chip, &Pressable::clicked, this, [this, sort] {
            if (sort == selected_) return;
            setSelected(sort);
            emit picked(sort);
        });
        chips_.push_back(chip);
    }
    setSelected(selected);
}

void HomeChips::setSelected(HomeSort sort) {
    selected_ = sort;
    for (Chip* chip : chips_) chip->setSelected(chip->sort == sort);
    layout();
}

Pressable* HomeChips::chip(HomeSort sort) const {
    for (Chip* chip : chips_) {
        if (chip->sort == sort) return chip;
    }
    return nullptr;
}

void HomeChips::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) layout();
}

void HomeChips::layout() {
    // Left to right, starting a new line when the next chip would cross the right edge.
    double x = 0;
    double y = 0;
    const double rowH = chips_.empty() ? 0 : chips_.front()->height();
    std::optional<QRectF> target;
    for (Chip* chip : chips_) {
        if (x > 0 && width() > 0 && x + chip->width() > width()) {
            x = 0;
            y += rowH + SPACING;
        }
        chip->setPosition(QPointF(x, y));
        if (chip->sort == selected_) target = QRectF(chip->position(), chip->size());
        x += chip->width() + SPACING;
    }
    const double height = y + rowH;
    selector_->setSize(QSizeF(width(), height));
    selector_->setTarget(target);
    setImplicitHeight(height + BOTTOM);
}

}  // namespace apollo::ui
