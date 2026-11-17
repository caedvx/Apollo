// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/eq/eq_rows.hpp"

#include <algorithm>

#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/eq/eq_math.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

// ProfileRow

namespace {
constexpr double ROW_PAD_X = 10;
constexpr double ROW_PAD_Y = 9;
constexpr double CHECK_BOX = 18;
constexpr double CHECK_ICON = 16;
constexpr double CHECK_GAP = 8;
constexpr double ROW_RADIUS = 8;

QFont rowFont(bool selected) {
    QFont font = type::body();
    font.setWeight(selected ? QFont::DemiBold : QFont::Medium);
    return font;
}
}  // namespace

ProfileRow::ProfileRow(QQuickItem* parent) : ContextPressable(parent) {
    new HoverBackground(this, ROW_RADIUS);
    fill_ = new RoundedRect(this);
    fill_->setRadius(ROW_RADIUS);
    fill_->setColor(colors::Glass);
    check_ = new Icon(QStringLiteral("check"), colors::OnBg, CHECK_ICON, this);
    label_ = new Text(QString(), rowFont(false), colors::OnBg, this);
    restyle();
}

void ProfileRow::setLabel(const QString& label) {
    label_->setText(label);
    layout();
}

const QString& ProfileRow::label() const { return label_->text(); }

void ProfileRow::setSelected(bool selected) {
    selected_ = selected;
    restyle();
}

void ProfileRow::setEditing(bool editing) {
    editing_ = editing;
    restyle();
}

void ProfileRow::restyle() {
    fill_->setVisible(selected_ || editing_);
    check_->setVisible(selected_);
    label_->setFont(rowFont(selected_));
    layout();
}

void ProfileRow::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    layout();
}

void ProfileRow::layout() {
    const double h = ROW_PAD_Y * 2 + std::max(CHECK_BOX, label_->implicitHeight());
    setImplicitHeight(h);
    fill_->setSize(QSizeF(width(), h));
    check_->setPosition(QPointF(ROW_PAD_X + (CHECK_BOX - CHECK_ICON) / 2, (h - CHECK_ICON) / 2));
    const double textX = ROW_PAD_X + CHECK_BOX + CHECK_GAP;
    label_->setPosition(QPointF(textX, (h - label_->implicitHeight()) / 2));
    label_->setWidth(std::max(0.0, width() - textX - ROW_PAD_X));
}

// FilterRow

namespace {
constexpr double FILTER_PAD_Y = 4;
constexpr double CHIP_PAD_X = 10;
constexpr double CHIP_PAD_Y = 8;
constexpr double CHIP_RADIUS = 8;
constexpr double REMOVE_SIZE = 30;
constexpr double REMOVE_ICON = 16;
}  // namespace

FilterRow::FilterRow(UiContext& ui, QQuickItem* parent) : Pressable(parent) {
    // The row only lights up under the pointer; its controls take the clicks.
    unsetCursor();
    new HoverBackground(this);
    number_ = new Text(QString(), type::num(), colors::OnBgMuted, this);
    switch_ = new Switch(ui, this);

    type_ = new Pressable(this);
    auto* chip = new RoundedRect(type_);
    chip->setRadius(CHIP_RADIUS);
    chip->setBorder(colors::Outline, 1);
    typeLabel_ = new Text(QString(), type::num(), colors::OnBg, type_);
    typeLabel_->setPosition(QPointF(CHIP_PAD_X, CHIP_PAD_Y));
    typeLabel_->setWidth(TYPE_W - 2 * CHIP_PAD_X);
    type_->setSize(QSizeF(TYPE_W, CHIP_PAD_Y * 2 + typeLabel_->implicitHeight()));
    chip->setSize(type_->size());

    fc_ = new NumberBox(ui, QStringLiteral("Hz"), this);
    gain_ = new NumberBox(ui, QStringLiteral("dB"), this);
    q_ = new NumberBox(ui, QStringLiteral("Q"), this);
    remove_ = new IconButton(ui, QStringLiteral("close"), QStringLiteral("Remove filter"), this, REMOVE_SIZE, REMOVE_ICON);
    remove_->setTint(colors::OnBgMuted);

    // Columns left to right, each centred in the row's height.
    const double rowH = FILTER_PAD_Y * 2 + std::max({fc_->implicitHeight(), type_->height(), REMOVE_SIZE});
    double x = 0;
    auto place = [&](QQuickItem* item, double width, double itemW, double itemH) {
        item->setPosition(QPointF(x, std::round((rowH - itemH) / 2)));
        if (itemW > 0) item->setWidth(itemW);
        x += width + GAP;
    };
    number_->setText(QStringLiteral("00"));
    place(number_, NUMBER_W, 0, number_->implicitHeight());
    number_->setX(6);
    place(switch_, SWITCH_W, 0, switch_->height());
    place(type_, TYPE_W, 0, type_->height());
    place(fc_, FREQ_W, FREQ_W, fc_->implicitHeight());
    place(gain_, GAIN_W, GAIN_W, gain_->implicitHeight());
    place(q_, Q_W, Q_W, q_->implicitHeight());
    place(remove_, REMOVE_SIZE, 0, REMOVE_SIZE);
    setImplicitSize(x - GAP, rowH);
    setHeight(rowH);

    connect(switch_, &Switch::toggled, this, [this](bool on) {
        EqFilter next = filter_;
        next.enabled = on;
        emit changed(next);
    });
    connect(type_, &Pressable::clicked, this, [this] { emit changed(eq_math::nextType(filter_)); });
    connect(fc_, &NumberBox::valueEdited, this, [this](double v) { emit changed(eq_math::withFc(filter_, v)); });
    connect(gain_, &NumberBox::valueEdited, this, [this](double v) { emit changed(eq_math::withGain(filter_, v)); });
    connect(q_, &NumberBox::valueEdited, this, [this](double v) { emit changed(eq_math::withQ(filter_, v)); });
    connect(remove_, &Pressable::clicked, this, &FilterRow::removeClicked);
}

void FilterRow::setFilter(int index, const EqFilter& filter) {
    filter_ = filter;
    number_->setText(QString::number(index + 1));
    switch_->setChecked(filter.enabled);
    typeLabel_->setText(QString::fromUtf8(code(filter.type)));
    fc_->setValue(filter.fc);
    gain_->setValue(filter.gainDb);
    q_->setValue(filter.q);
}

}  // namespace apollo::ui
