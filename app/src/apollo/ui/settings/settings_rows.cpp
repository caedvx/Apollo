// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/settings/settings_rows.hpp"

#include <QQuickWindow>
#include <QSGTextNode>
#include <QTextLayout>
#include <algorithm>
#include <cmath>

#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui::settings {

namespace {

/// Lays `text` out in lines no wider than `width` (no limit when width <= 0) and returns the height used.
double layOut(QTextLayout& layout, double width) {
    layout.beginLayout();
    double y = 0;
    while (true) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) break;
        line.setLineWidth(width > 0 ? width : 1e6);
        line.setPosition(QPointF(0, y));
        y += line.height();
    }
    layout.endLayout();
    return y;
}

// SettingsScreen sizes, in logical pixels.
constexpr double TOGGLE_PAD_Y = 12;
constexpr double TOGGLE_GAP = 20;
constexpr double DETAIL_TOP = 2;
constexpr double CHOICE_PAD_X = 10;
constexpr double CHOICE_PAD_Y = 9;
constexpr double CHOICE_RADIUS = 8;
constexpr double CHECK_BOX = 18;
constexpr double CHECK_ICON = 16;
constexpr double CHECK_GAP = 8;
constexpr double SEGMENT_ROW_PAD_Y = 8;
constexpr double SEGMENT_GAP = 12;
constexpr double LINK_PAD_Y = 4;

}  // namespace

// --- WrapText ---

WrapText::WrapText(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent)
    : QQuickItem(parent), text_(text), font_(font), color_(color) {
    setFlag(ItemHasContents);
    measure();
}

void WrapText::setText(const QString& text) {
    if (text == text_) return;
    text_ = text;
    measure();
    update();
}

void WrapText::setColor(const QColor& color) {
    color_ = color;
    update();
}

double WrapText::heightFor(double width) const {
    if (text_.isEmpty()) return 0;
    QTextLayout layout(text_, font_);
    return std::ceil(layOut(layout, width));
}

void WrapText::measure() {
    QTextLayout layout(text_, font_);
    const double oneLine = text_.isEmpty() ? 0 : layOut(layout, 0);
    setImplicitWidth(text_.isEmpty() ? 0 : std::ceil(layout.lineAt(0).naturalTextWidth()));
    setImplicitHeight(width() > 0 ? heightFor(width()) : std::ceil(oneLine));
}

void WrapText::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) {
        measure();
        update();
    }
}

QSGNode* WrapText::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGTextNode*>(old);
    if (!node) node = window()->createTextNode();
    node->clear();
    QTextLayout layout(text_, font_);
    layOut(layout, width());
    node->setColor(color_);
    node->setRenderType(QSGTextNode::QtRendering);
    node->addTextLayout(QPointF(0, 0), &layout);
    return node;
}

// --- Stack ---

Stack::Stack(QQuickItem* parent) : QQuickItem(parent) {}

// ~QQuickItem unparents the items, which emits visibleChanged; by then this is no longer a Stack to lay out.
Stack::~Stack() {
    for (const Entry& e : entries_) e.item->disconnect(this);
}

void Stack::add(QQuickItem* item, double above, double below, bool stretch) {
    // Both parents: the visual one to draw it, the QObject one so it is deleted with the stack and findChild sees it.
    item->setParent(this);
    item->setParentItem(this);
    entries_.push_back({item, above, below, stretch});
    connect(item, &QQuickItem::implicitHeightChanged, this, &Stack::layout);
    connect(item, &QQuickItem::implicitWidthChanged, this, &Stack::layout);
    connect(item, &QQuickItem::visibleChanged, this, &Stack::layout);
    layout();
}

void Stack::clear() {
    for (const Entry& e : entries_) {
        e.item->disconnect(this);
        delete e.item;
    }
    entries_.clear();
    layout();
}

void Stack::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) layout();
}

void Stack::layout() {
    // Giving an item its width can change its height, which calls back here; the loop below reads the new height.
    if (laying_) return;
    laying_ = true;
    double y = 0;
    for (const Entry& e : entries_) {
        if (!e.item->isVisible()) continue;
        y += e.above;
        e.item->setPosition(QPointF(0, y));
        e.item->setWidth(e.stretch ? width() : e.item->implicitWidth());
        e.item->setHeight(e.item->implicitHeight());
        y += e.item->implicitHeight() + e.below;
    }
    laying_ = false;
    setImplicitHeight(y);
}

// --- ToggleRow ---

ToggleRow::ToggleRow(UiContext& ui, const QString& title, const QString& detail, QQuickItem* parent)
    : Pressable(parent) {
    title_ = new Text(title, type::body(), colors::OnBg, this);
    detail_ = new WrapText(detail, type::detail(), colors::OnBgMuted, this);
    switch_ = new Switch(ui, this);
    connect(switch_, &Switch::toggled, this, &ToggleRow::toggled);
    connect(this, &Pressable::clicked, this, [this] {
        switch_->setChecked(!switch_->checked());
        emit toggled(switch_->checked());
    });
    layout();
}

void ToggleRow::setOn(bool on) {
    if (on != switch_->checked()) switch_->setChecked(on);
}

bool ToggleRow::on() const { return switch_->checked(); }

void ToggleRow::setDetail(const QString& detail) {
    detail_->setText(detail);
    layout();
}

const QString& ToggleRow::detail() const { return detail_->text(); }

void ToggleRow::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    if (next.width() != previous.width()) layout();
}

void ToggleRow::layout() {
    const double textW = std::max(0.0, width() - TOGGLE_GAP - switch_->width());
    title_->setPosition(QPointF(0, 0));
    title_->setWidth(textW);
    detail_->setWidth(textW);
    const double textH = title_->implicitHeight() + DETAIL_TOP + detail_->implicitHeight();
    const double rowH = std::max(textH, switch_->height());
    // Both centred in the row, as Row(verticalAlignment = CenterVertically).
    const double textTop = TOGGLE_PAD_Y + (rowH - textH) / 2;
    title_->setY(textTop);
    detail_->setPosition(QPointF(0, textTop + title_->implicitHeight() + DETAIL_TOP));
    switch_->setPosition(QPointF(width() - switch_->width(), TOGGLE_PAD_Y + (rowH - switch_->height()) / 2));
    setImplicitHeight(rowH + 2 * TOGGLE_PAD_Y);
}

// --- ChoiceRow ---

ChoiceRow::ChoiceRow(const QString& title, QQuickItem* parent) : Pressable(parent) {
    fill_ = new RoundedRect(this);
    fill_->setRadius(CHOICE_RADIUS);
    fill_->setZ(-2);
    new HoverBackground(this, CHOICE_RADIUS);
    check_ = new Icon(QStringLiteral("check"), colors::OnBg, CHECK_ICON, this);
    title_ = new Text(title, type::body(), colors::OnBg, this);
    setSelected(false);
    setImplicitHeight(2 * CHOICE_PAD_Y + std::max(CHECK_BOX, title_->implicitHeight()));
}

void ChoiceRow::setSelected(bool selected) {
    selected_ = selected;
    fill_->setColor(selected ? colors::Glass : QColor(Qt::transparent));
    check_->setVisible(selected);
}

void ChoiceRow::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    fill_->setSize(next.size());
    const double mid = next.height() / 2;
    const double boxX = CHOICE_PAD_X;
    check_->setPosition(QPointF(boxX + (CHECK_BOX - CHECK_ICON) / 2, mid - CHECK_ICON / 2));
    const double textX = boxX + CHECK_BOX + CHECK_GAP;
    title_->setPosition(QPointF(textX, mid - title_->implicitHeight() / 2));
    title_->setWidth(std::max(0.0, next.width() - textX - CHOICE_PAD_X));
}

// --- SegmentRow ---

SegmentRow::SegmentRow(UiContext& ui, const QString& title, const QString& detail, const QStringList& options,
                       QQuickItem* parent)
    : QQuickItem(parent) {
    title_ = new Text(title, type::body(), colors::OnBg, this);
    detail_ = new WrapText(detail, type::detail(), colors::OnBgMuted, this);
    segmented_ = new Segmented(ui, options, this);
    connect(segmented_, &Segmented::selected, this, [this](int index) {
        selected_ = index;
        emit picked(index);
    });
    layout();
}

void SegmentRow::setSelected(int index) {
    selected_ = index;
    segmented_->setSelected(index);
}

void SegmentRow::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) layout();
}

void SegmentRow::layout() {
    // the old UI toolkit gives the text column weight(1f) and the Segmented its own width, with no gap between them; a small
    // gap keeps a long detail line from touching the pill.
    const double textW = std::max(0.0, width() - segmented_->width() - SEGMENT_GAP);
    title_->setWidth(textW);
    detail_->setWidth(textW);
    const double textH = title_->implicitHeight() + detail_->implicitHeight();
    const double rowH = std::max(textH, segmented_->height());
    const double textTop = SEGMENT_ROW_PAD_Y + (rowH - textH) / 2;
    title_->setPosition(QPointF(0, textTop));
    detail_->setPosition(QPointF(0, textTop + title_->implicitHeight()));
    segmented_->setPosition(QPointF(width() - segmented_->width(), SEGMENT_ROW_PAD_Y + (rowH - segmented_->height()) / 2));
    setImplicitHeight(rowH + 2 * SEGMENT_ROW_PAD_Y);
}

// --- TextLink ---

TextLink::TextLink(const QString& label, QQuickItem* parent) : Pressable(parent) {
    label_ = new Text(label, type::detail(), colors::OnBgMuted, this);
    label_->setPosition(QPointF(0, LINK_PAD_Y));
    setImplicitSize(label_->implicitWidth(), label_->implicitHeight() + 2 * LINK_PAD_Y);
}

QString TextLink::label() const { return label_->text(); }

}  // namespace apollo::ui::settings
