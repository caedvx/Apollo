// SPDX-License-Identifier: AGPL-3.0-or-later
// The editable controls. Both edit through Qt's private QQuickTextInput (the engine behind Qt Quick's TextInput: cursor,
// selection, IME, undo, clipboard); there is no public C++ text-entry item in Qt Quick.
#include <QFontMetricsF>
#include <QtQuick/private/qquicktextinput_p.h>

#include <algorithm>

#include "apollo/ui/controls/control_math.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

QQuickTextInput* makeInput(QQuickItem* parent, const QFont& font) {
    auto* input = new QQuickTextInput(parent);
    input->setFont(font);
    input->setColor(colors::OnBg);  // the cursor takes the text colour
    input->setSelectionColor(colors::white(0.28));
    input->setSelectedTextColor(colors::OnBg);
    input->setSelectByMouse(true);
    input->setRenderType(QQuickTextInput::QtRendering);
    input->setVAlign(QQuickTextInput::AlignVCenter);
    input->setClip(true);
    return input;
}

}  // namespace

// NumberBox

namespace {
constexpr double NUMBER_HEIGHT = 32;
constexpr double NUMBER_RADIUS = 8;
constexpr double NUMBER_PAD = 10;
}  // namespace

NumberBox::NumberBox(UiContext&, const QString& unit, QQuickItem* parent) : QQuickItem(parent) {
    background_ = new RoundedRect(this);
    background_->setColor(colors::Glass);
    background_->setBorder(colors::Outline, 1);
    background_->setRadius(NUMBER_RADIUS);
    QFont font = type::num();
    font.setPointSizeF(12 * 0.75);  // the old app: num at 12 sp
    input_ = makeInput(this, font);
    unit_ = new Text(unit, type::num(), colors::Faint, this);
    connect(input_, &QQuickTextInput::textEdited, this, [this] {
        if (auto value = controls::parseNumber(input_->text())) emit valueEdited(*value);
    });
    setValue(0);
    setImplicitSize(84, NUMBER_HEIGHT);
}

void NumberBox::setValue(double value) {
    // Keep what is being typed while it still means this value ("1." stays "1." rather than snapping to "1").
    auto typed = controls::parseNumber(input_->text());
    if (typed && controls::formatNumber(*typed) == controls::formatNumber(value)) return;
    input_->setText(controls::formatNumber(value));
}

void NumberBox::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    background_->setSize(next.size());
    const double unitW = unit_->implicitWidth();
    unit_->setPosition(QPointF(next.width() - NUMBER_PAD - unitW, (next.height() - unit_->implicitHeight()) / 2));
    input_->setPosition(QPointF(NUMBER_PAD, 0));
    input_->setSize(QSizeF(std::max(0.0, next.width() - 2 * NUMBER_PAD - unitW), next.height()));
}

// TextField

namespace {
constexpr double FIELD_HEIGHT = 40;
constexpr double FIELD_RADIUS = 10;
constexpr double FIELD_PAD = 12;
}  // namespace

TextField::TextField(UiContext&, const QString& placeholder, bool password, QQuickItem* parent)
    : QQuickItem(parent), pad_(FIELD_PAD) {
    background_ = new RoundedRect(this);
    background_->setColor(colors::Glass);
    background_->setRadius(FIELD_RADIUS);
    placeholder_ = new Text(placeholder, type::body(), colors::OnBgMuted, this);
    input_ = makeInput(this, type::body());
    if (password) {
        input_->setEchoMode(QQuickTextInput::Password);
        // the old UI toolkit's PasswordVisualTransformation masks with a bullet (U+2022); Qt's default, a black circle
        // (U+25CF), draws about twice as big.
        input_->setPasswordCharacter(QString(QChar(0x2022)));
    }
    connect(input_, &QQuickTextInput::textEdited, this, [this] { emit edited(input_->text()); });
    connect(input_, &QQuickTextInput::accepted, this, &TextField::submitted);
    connect(input_, &QQuickTextInput::textChanged, this, &TextField::restyle);
    connect(input_, &QQuickItem::activeFocusChanged, this, &TextField::restyle);
    restyle();
    setImplicitSize(280, FIELD_HEIGHT);
}

QString TextField::text() const { return input_->text(); }

void TextField::setText(const QString& text) { input_->setText(text); }

void TextField::focusField() { input_->forceActiveFocus(Qt::OtherFocusReason); }

void TextField::setBare(const QFont& font) {
    background_->setVisible(false);
    pad_ = 0;
    input_->setFont(font);
    QFont hint = font;
    hint.setWeight(QFont::Medium);
    placeholder_->setFont(hint);
    setImplicitHeight(QFontMetricsF(font).height());
    polishGeometry();
}

void TextField::restyle() {
    placeholder_->setVisible(input_->text().isEmpty());
    // The outline firms up while the field has the keyboard, so it is clear where typing goes.
    background_->setBorder(input_->hasActiveFocus() ? colors::OutlineStrong : colors::Outline, 1);
}

void TextField::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    polishGeometry();
}

void TextField::polishGeometry() {
    const QSizeF size = this->size();
    background_->setSize(size);
    const double inner = std::max(0.0, size.width() - 2 * pad_);
    input_->setPosition(QPointF(pad_, 0));
    input_->setSize(QSizeF(inner, size.height()));
    placeholder_->setPosition(QPointF(pad_, (size.height() - placeholder_->implicitHeight()) / 2));
    placeholder_->setSize(QSizeF(std::min(inner, placeholder_->implicitWidth()), placeholder_->implicitHeight()));
}

}  // namespace apollo::ui
