// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/eq/eq_dialogs.hpp"

#include <QClipboard>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QRegularExpression>
#include <algorithm>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {
// Material 3 AlertDialog: 28 px corners, 24 px padding, 16 under the title, 24 above the buttons, 8 between them,
// 280..560 px wide, on a scrim of black at 32 %.
constexpr double RADIUS = 28;
constexpr double PAD = 24;
constexpr double TITLE_GAP = 16;
constexpr double BUTTONS_GAP = 24;
constexpr double BUTTON_SPACING = 8;
constexpr double MIN_WIDTH = 280;
constexpr double MAX_WIDTH = 560;
constexpr double EDGE = 24;
constexpr double SCRIM_ALPHA = 0.32;
}  // namespace

EqDialog::EqDialog(UiContext& ui, QQuickItem* root, const QString& title) : QQuickItem(root), ui_(ui) {
    setZ(1000);
    setAcceptedMouseButtons(Qt::AllButtons);
    setFlag(ItemIsFocusScope);
    scrim_ = new RoundedRect(this);
    scrim_->setColor(QColor::fromRgbF(0, 0, 0, SCRIM_ALPHA));
    panel_ = new RoundedRect(this);
    panel_->setColor(colors::Surface2);
    panel_->setRadius(RADIUS);
    title_ = new Text(title, type::title(), colors::OnBg, panel_);
    title_->setPosition(QPointF(PAD, PAD));
    content_ = new QQuickItem(panel_);
    connect(content_, &QQuickItem::implicitHeightChanged, this, &EqDialog::layout);

    setOpacity(0);
    shown_ = new Tween(0, [this](double v) {
        setOpacity(v);
        if (closing_ && v <= 0) deleteLater();
    }, this);
    shown_->to(1, motion::QUICK);
    auto fit = [this, root] { setSize(root->size()); };
    connect(root, &QQuickItem::widthChanged, this, fit);
    connect(root, &QQuickItem::heightChanged, this, fit);
    fit();
}

PillButton* EqDialog::addButton(const QString& text, bool primary) {
    auto* button = new PillButton(ui_, text, primary, {}, panel_);
    buttons_.push_back(button);
    layout();
    return button;
}

void EqDialog::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    layout();
}

void EqDialog::layout() {
    scrim_->setSize(size());
    const double w = std::clamp(width() - 2 * EDGE, MIN_WIDTH, MAX_WIDTH);
    const double inner = w - 2 * PAD;
    title_->setWidth(inner);
    content_->setPosition(QPointF(PAD, PAD + title_->implicitHeight() + TITLE_GAP));
    content_->setWidth(inner);
    content_->setHeight(content_->implicitHeight());
    const double buttonsY = content_->y() + content_->height() + BUTTONS_GAP;
    double x = w - PAD;
    double buttonsH = 0;
    for (PillButton* button : buttons_) {
        x -= button->implicitWidth();
        button->setPosition(QPointF(x, buttonsY));
        x -= BUTTON_SPACING;
        buttonsH = std::max(buttonsH, button->implicitHeight());
    }
    const double h = buttonsY + buttonsH + PAD;
    panel_->setSize(QSizeF(w, h));
    panel_->setPosition(QPointF(std::round((width() - w) / 2), std::round((height() - h) / 2)));
}

QRectF EqDialog::panelRect() const { return QRectF(panel_->position(), panel_->size()); }

void EqDialog::close() {
    if (closing_) return;
    closing_ = true;
    setEnabled(false);
    emit closed();
    shown_->to(0, motion::FADE_OUT_FAST);
}

void EqDialog::mousePressEvent(QMouseEvent* event) {
    if (!panelRect().contains(event->position())) close();
    event->accept();
}

void EqDialog::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        close();
        event->accept();
        return;
    }
    QQuickItem::keyPressEvent(event);
}

// RenameDialog

RenameDialog* RenameDialog::open(UiContext& ui, QQuickItem* anchor, const QString& name,
                                 std::function<void(const QString&)> rename) {
    if (!anchor || !anchor->window()) return nullptr;
    return new RenameDialog(ui, anchor->window()->contentItem(), name, std::move(rename));
}

RenameDialog::RenameDialog(UiContext& ui, QQuickItem* root, const QString& name, std::function<void(const QString&)> rename)
    : EqDialog(ui, root, QStringLiteral("Rename profile")), rename_(std::move(rename)) {
    field_ = new TextField(ui, QStringLiteral("Name"), false, content());
    field_->setText(name);
    connect(content(), &QQuickItem::widthChanged, field_, [this] { field_->setWidth(content()->width()); });
    content()->setImplicitHeight(field_->implicitHeight());
    connect(addButton(QStringLiteral("Rename"), true), &Pressable::clicked, this, &RenameDialog::confirm);
    connect(addButton(QStringLiteral("Cancel"), false), &Pressable::clicked, this, &EqDialog::close);
    connect(field_, &TextField::submitted, this, &RenameDialog::confirm);
    layout();
    field_->setWidth(content()->width());
    field_->focusField();
}

void RenameDialog::confirm() {
    if (rename_) rename_(field_->text().trimmed());
    close();
}

// ImportDialog

namespace {
constexpr double FIELD_GAP = 10;
constexpr double AREA_MIN_HEIGHT = 180;
constexpr double AREA_PAD = 12;
constexpr double AREA_RADIUS = 10;
constexpr int PREVIEW_LINES = 9;

QStringList linesOf(const QString& text) {
    static const QRegularExpression lineBreak(QStringLiteral("\r\n|\n|\r"));
    return text.split(lineBreak);
}
}  // namespace

ImportDialog* ImportDialog::open(UiContext& ui, QQuickItem* anchor, Importer importer) {
    if (!anchor || !anchor->window()) return nullptr;
    return new ImportDialog(ui, anchor->window()->contentItem(), std::move(importer));
}

ImportDialog::ImportDialog(UiContext& ui, QQuickItem* root, Importer importer)
    : EqDialog(ui, root, QStringLiteral("Import EQ profile")), import_(std::move(importer)) {
    name_ = new TextField(ui, QStringLiteral("Name, e.g. HD600"), false, content());

    area_ = new Pressable(content());
    areaFrame_ = new RoundedRect(area_);
    areaFrame_->setColor(colors::Glass);
    areaFrame_->setBorder(colors::Outline, 1);
    areaFrame_->setRadius(AREA_RADIUS);
    area_->setClip(true);
    hint_ = new Text(QStringLiteral("Paste the squig.link / AutoEq export"), type::body(), colors::Faint, area_);
    howTo_ = new Text(QStringLiteral("Click here or press Ctrl+V to paste it from the clipboard"), type::detail(),
                      colors::Faint, area_);
    for (int i = 0; i < PREVIEW_LINES; ++i) lines_.push_back(new Text(QString(), type::body(), colors::OnBg, area_));
    connect(area_, &Pressable::clicked, this, &ImportDialog::pasteClipboard);

    error_ = new Text(QStringLiteral("Couldn't read that. Paste the whole export, including its Filter lines."),
                      type::detail(), colors::Error, content());
    error_->setVisible(false);

    connect(addButton(QStringLiteral("Import"), true), &Pressable::clicked, this, &ImportDialog::confirm);
    connect(addButton(QStringLiteral("Cancel"), false), &Pressable::clicked, this, &EqDialog::close);
    connect(content(), &QQuickItem::widthChanged, this, &ImportDialog::showText);
    showText();
    forceActiveFocus(Qt::PopupFocusReason);
}

bool ImportDialog::failed() const { return error_->isVisible(); }

void ImportDialog::setText(const QString& text) {
    text_ = text;
    error_->setVisible(false);
    showText();
}

void ImportDialog::pasteClipboard() { setText(QGuiApplication::clipboard()->text()); }

void ImportDialog::confirm() {
    const bool imported = import_ && import_(name_->text(), text_);
    if (imported) {
        close();
        return;
    }
    error_->setVisible(true);
    showText();
}

void ImportDialog::keyPressEvent(QKeyEvent* event) {
    // The name field takes its own Ctrl+V; anywhere else it fills the export box.
    if (event->matches(QKeySequence::Paste)) {
        pasteClipboard();
        event->accept();
        return;
    }
    EqDialog::keyPressEvent(event);
}

void ImportDialog::showText() {
    const double w = content()->width();
    name_->setWidth(w);
    const double lineH = lines_.front()->implicitHeight();
    const double areaY = name_->implicitHeight() + FIELD_GAP;
    area_->setPosition(QPointF(0, areaY));
    area_->setSize(QSizeF(w, AREA_MIN_HEIGHT));
    areaFrame_->setSize(area_->size());

    const bool empty = text_.isEmpty();
    hint_->setVisible(empty);
    howTo_->setVisible(empty);
    hint_->setPosition(QPointF(AREA_PAD, AREA_PAD));
    hint_->setWidth(w - 2 * AREA_PAD);
    howTo_->setPosition(QPointF(AREA_PAD, AREA_PAD + hint_->implicitHeight() + 4));
    howTo_->setWidth(w - 2 * AREA_PAD);

    // The first lines of the pasted text; the last row says how many more there are.
    const QStringList lines = empty ? QStringList() : linesOf(text_);
    for (int i = 0; i < PREVIEW_LINES; ++i) {
        Text* row = lines_[static_cast<std::size_t>(i)];
        QString line = i < lines.size() ? lines[i] : QString();
        if (i == PREVIEW_LINES - 1 && lines.size() > PREVIEW_LINES) {
            line = QStringLiteral("… %1 more lines").arg(lines.size() - PREVIEW_LINES + 1);
            row->setColor(colors::OnBgMuted);
        } else {
            row->setColor(colors::OnBg);
        }
        row->setText(line);
        row->setVisible(!line.isEmpty());
        row->setPosition(QPointF(AREA_PAD, AREA_PAD + i * lineH));
        row->setWidth(w - 2 * AREA_PAD);
    }

    double h = areaY + AREA_MIN_HEIGHT;
    error_->setPosition(QPointF(0, h + FIELD_GAP));
    error_->setWidth(w);
    if (error_->isVisible()) h += FIELD_GAP + error_->implicitHeight();
    content()->setImplicitHeight(h);
}

}  // namespace apollo::ui
