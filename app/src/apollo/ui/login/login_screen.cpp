// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/login/login_screen.hpp"

#include <QKeyEvent>
#include <QQuickWindow>
#include <algorithm>
#include <cmath>
#include <vector>

#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {
constexpr double COLUMN = 360;
constexpr double GAP = 12;
}  // namespace

LoginScreen::LoginScreen(UiContext& ui, const QString& serverUrl, const QString& user, QQuickItem* parent)
    : QQuickItem(parent), urlText_(serverUrl), userText_(user) {
    ground_ = new RoundedRect(this);
    ground_->setColor(colors::Bg);
    title_ = new Text(QStringLiteral("Apollo"), type::display(), colors::OnBg, this);
    subtitle_ = new Text(QStringLiteral("Sign in to your Navidrome server"), type::detail(), colors::OnBgMuted, this);
    url_ = new TextField(ui, QStringLiteral("Server"), false, this);
    user_ = new TextField(ui, QStringLiteral("Username"), false, this);
    password_ = new TextField(ui, QStringLiteral("Password"), true, this);
    url_->setObjectName(QStringLiteral("server"));
    user_->setObjectName(QStringLiteral("user"));
    password_->setObjectName(QStringLiteral("password"));
    fields_ = {url_, user_, password_};
    url_->setText(serverUrl);
    user_->setText(user);
    error_ = new Text(QString(), type::body(), colors::Error, this);
    error_->setVisible(false);
    button_ = new PillButton(ui, QStringLiteral("Sign in"), true, QString(), this);
    button_->setObjectName(QStringLiteral("signIn"));
    button_->enableSquish(ui.glass);

    connect(url_, &TextField::edited, this, [this](const QString& text) { urlText_ = text; });
    connect(user_, &TextField::edited, this, [this](const QString& text) { userText_ = text; });
    connect(password_, &TextField::edited, this, [this](const QString& text) {
        passwordText_ = text;
        refreshButton();
    });
    // the old app submits on the password field's Done; Enter in the other two does the same here (the guard in
    // submit() still needs a password).
    for (TextField* field : fields_) {
        connect(field, &TextField::submitted, this, &LoginScreen::submit);
        connect(field, &QQuickItem::implicitHeightChanged, this, &LoginScreen::layout);
    }
    connect(button_, &PillButton::clicked, this, &LoginScreen::submit);
    connect(button_, &QQuickItem::implicitHeightChanged, this, &LoginScreen::layout);
    for (Text* text : {title_, subtitle_, error_}) connect(text, &QQuickItem::implicitHeightChanged, this, &LoginScreen::layout);

    refreshButton();
    followParent();
    layout();
    if (window()) itemChange(ItemSceneChange, ItemChangeData(window()));
}

void LoginScreen::setError(const QString& error) {
    error_->setText(error);
    error_->setVisible(!error.isEmpty());
    layout();
}

void LoginScreen::setBusy(bool busy) {
    busy_ = busy;
    button_->setText(busy ? QStringLiteral("Connecting…") : QStringLiteral("Sign in"));
    refreshButton();
}

void LoginScreen::submit() {
    if (busy_ || passwordText_.isEmpty()) return;
    emit submitted(urlText_.trimmed(), userText_.trimmed(), passwordText_);
}

// Material's disabled button: the content colour at 12 % for the fill and 38 % for the label.
void LoginScreen::refreshButton() {
    const bool enabled = !busy_ && !passwordText_.isEmpty();
    button_->setEnabled(enabled);
    if (enabled) button_->setColors(colors::OnBg, colors::Bg);
    else button_->setColors(colors::white(0.12), colors::white(0.38));
}

// Column of 360 with 12 between rows, centred both ways; the error row only takes space when shown.
void LoginScreen::layout() {
    ground_->setSize(size());
    std::vector<QQuickItem*> rows{title_, subtitle_, url_, user_, password_};
    if (error_->isVisible()) rows.push_back(error_);
    rows.push_back(button_);
    double total = GAP * static_cast<double>(rows.size() - 1);
    for (QQuickItem* row : rows) total += row->implicitHeight();
    const double x = std::round((width() - COLUMN) / 2);
    double y = std::round((height() - total) / 2);
    for (QQuickItem* row : rows) {
        row->setPosition(QPointF(x, y));
        row->setSize(QSizeF(COLUMN, row->implicitHeight()));
        y += row->implicitHeight() + GAP;
    }
}

void LoginScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void LoginScreen::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change == ItemParentHasChanged) followParent();
    // Desktop nicety the old app leaves out: start typing in the first empty field.
    if (change == ItemSceneChange && data.window) {
        const auto empty = std::ranges::find_if(fields_, [this](TextField* f) {
            return (f == url_ ? urlText_ : f == user_ ? userText_ : passwordText_).isEmpty();
        });
        (empty == fields_.end() ? password_ : *empty)->focusField();
    }
}

void LoginScreen::followParent() {
    disconnect(parentWidth_);
    disconnect(parentHeight_);
    QQuickItem* parent = parentItem();
    if (!parent) return;
    auto fill = [this] { setSize(parentItem()->size()); };
    parentWidth_ = connect(parent, &QQuickItem::widthChanged, this, fill);
    parentHeight_ = connect(parent, &QQuickItem::heightChanged, this, fill);
    fill();
}

// Tab and Shift+Tab walk the three fields, as the old UI toolkit's single-line fields do on desktop. The field's own input
// leaves Tab unhandled, so the key reaches us here.
void LoginScreen::keyPressEvent(QKeyEvent* event) {
    const bool forward = event->key() == Qt::Key_Tab && !(event->modifiers() & Qt::ShiftModifier);
    const bool back = event->key() == Qt::Key_Backtab || (event->key() == Qt::Key_Tab && (event->modifiers() & Qt::ShiftModifier));
    if (!forward && !back) {
        QQuickItem::keyPressEvent(event);
        return;
    }
    QQuickItem* focused = window() ? window()->activeFocusItem() : nullptr;
    const auto at = std::ranges::find_if(fields_, [focused](TextField* f) { return focused && (f == focused || f->isAncestorOf(focused)); });
    const int n = static_cast<int>(fields_.size());
    const int index = at == fields_.end() ? (forward ? -1 : n) : static_cast<int>(at - fields_.begin());
    fields_[static_cast<std::size_t>(((forward ? index + 1 : index - 1) % n + n) % n)]->focusField();
    event->accept();
}

}  // namespace apollo::ui
