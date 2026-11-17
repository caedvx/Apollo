// SPDX-License-Identifier: AGPL-3.0-or-later
// Port of shared-ui theme/Controls. TextField and NumberBox (the editable ones) are in text_fields.cpp.
#include "apollo/ui/controls/controls.hpp"

#include <QMouseEvent>
#include <QQuickWindow>
#include <QSGRectangleNode>
#include <QTimer>
#include <algorithm>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/control_math.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

QColor mix(const QColor& from, const QColor& to, double t) {
    const auto lerp = [t](float a, float b) { return static_cast<float>(a + (b - a) * t); };
    return QColor::fromRgbF(lerp(from.redF(), to.redF()), lerp(from.greenF(), to.greenF()),
                            lerp(from.blueF(), to.blueF()), lerp(from.alphaF(), to.alphaF()));
}

QColor withAlpha(QColor color, double factor) {
    color.setAlphaF(static_cast<float>(color.alphaF() * factor));
    return color;
}

QFont semiBold(QFont font) {
    font.setWeight(QFont::DemiBold);
    return font;
}

void centre(QQuickItem* child, const QSizeF& in) {
    child->setPosition(QPointF((in.width() - child->width()) / 2, (in.height() - child->height()) / 2));
}

}  // namespace

// ThinSlider

namespace {
constexpr double SLIDER_HEIGHT = 16;
constexpr double THUMB_RADIUS = 6;
}  // namespace

ThinSlider::ThinSlider(UiContext&, QQuickItem* parent) : QQuickItem(parent) {
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setKeepMouseGrab(true);
    track_ = new RoundedRect(this);
    fill_ = new RoundedRect(this);
    thumb_ = new RoundedRect(this);
    thumb_->setSize(QSizeF(2 * THUMB_RADIUS, 2 * THUMB_RADIUS));
    thumb_->setRadius(THUMB_RADIUS);
    thumb_->setVisible(false);
    setColors(colors::OnBg, colors::white(0.16));
    grow_ = new Tween(3, [this](double h) {
        thickness_ = h;
        layout();
    }, this);
    // Sizing triggers geometryChange, so it comes once the parts exist.
    setImplicitSize(120, SLIDER_HEIGHT);
    layout();
}

void ThinSlider::setValue(double value) {
    value_ = std::clamp(value, 0.0, 1.0);
    layout();
}

double ThinSlider::value() const { return value_; }

void ThinSlider::setColors(const QColor& active, const QColor& track) {
    track_->setColor(track);
    fill_->setColor(active);
    thumb_->setColor(active);
}

void ThinSlider::layout() {
    const double w = width();
    const double y = (height() - thickness_) / 2;
    const double r = thickness_ / 2;
    track_->setPosition(QPointF(0, y));
    track_->setSize(QSizeF(w, thickness_));
    track_->setRadius(r);
    const double filled = w * value_;
    fill_->setPosition(QPointF(0, y));
    fill_->setSize(QSizeF(filled, thickness_));
    fill_->setRadius(std::min(r, filled / 2));
    thumb_->setPosition(QPointF(filled - THUMB_RADIUS, height() / 2 - THUMB_RADIUS));
}

void ThinSlider::setActive(bool hovered, bool dragging) {
    const bool was = hovered_ || dragging_;
    hovered_ = hovered;
    dragging_ = dragging;
    const bool now = hovered_ || dragging_;
    thumb_->setVisible(now);
    if (now != was) grow_->to(now ? 5 : 3, motion::QUICK);
}

void ThinSlider::dragTo(double x) {
    setValue(controls::sliderValueAt(x, width()));
    emit moved(value_);
}

void ThinSlider::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    layout();
}

void ThinSlider::hoverEnterEvent(QHoverEvent*) { setActive(true, dragging_); }
void ThinSlider::hoverLeaveEvent(QHoverEvent*) { setActive(false, dragging_); }

void ThinSlider::mousePressEvent(QMouseEvent* event) {
    setActive(hovered_, true);
    dragTo(event->position().x());
    event->accept();
}

void ThinSlider::mouseMoveEvent(QMouseEvent* event) {
    if (dragging_) dragTo(event->position().x());
}

void ThinSlider::mouseReleaseEvent(QMouseEvent* event) {
    if (!dragging_) return;
    dragTo(event->position().x());
    setActive(hovered_, false);
    emit committed(value_);
}

void ThinSlider::mouseUngrabEvent() { setActive(hovered_, false); }

// PillButton

namespace {
constexpr double PILL_PAD_X = 16;
constexpr double PILL_PAD_Y = 9;
constexpr double PILL_ICON = 16;
constexpr double PILL_ICON_GAP = 6;
}  // namespace

PillButton::PillButton(UiContext& ui, const QString& text, bool primary, const QString& icon, QQuickItem* parent)
    : Pressable(parent), primary_(primary), container_(colors::OnBg), content_(colors::Bg) {
    background_ = new RoundedRect(this);
    if (!icon.isEmpty()) icon_ = new Icon(icon, colors::OnBg, PILL_ICON, this);
    label_ = new Text(text, semiBold(type::body()), colors::OnBg, this);
    enableSquish(ui.glass);
    connect(this, &Pressable::hoveredChanged, this, &PillButton::restyle);
    measure();
    restyle();
}

void PillButton::setText(const QString& text) {
    label_->setText(text);
    measure();
}

void PillButton::setColors(const QColor& container, const QColor& content) {
    container_ = container;
    content_ = content;
    restyle();
}

void PillButton::measure() {
    const double lead = icon_ ? PILL_ICON + PILL_ICON_GAP : 0;
    setImplicitSize(2 * PILL_PAD_X + lead + label_->implicitWidth(), 2 * PILL_PAD_Y + label_->implicitHeight());
    if (width() > 0) geometryChange(boundingRect(), boundingRect());
}

void PillButton::restyle() {
    QColor bg;
    if (primary_) bg = hovered() ? withAlpha(container_, 0.88) : container_;
    else bg = hovered() ? colors::white(0.08) : QColor(Qt::transparent);
    background_->setColor(bg);
    background_->setBorder(primary_ ? QColor(Qt::transparent) : colors::white(0.22), primary_ ? 0 : 1);
    const QColor fg = primary_ ? content_ : colors::OnBg;
    label_->setColor(fg);
    if (icon_) icon_->setColor(fg);
}

void PillButton::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    background_->setSize(next.size());
    background_->setRadius(next.height() / 2);
    // Content keeps its natural width and sits centred if the button is stretched.
    const double content = implicitWidth() - 2 * PILL_PAD_X;
    double x = std::max(PILL_PAD_X, (next.width() - content) / 2);
    if (icon_) {
        icon_->setPosition(QPointF(x, (next.height() - PILL_ICON) / 2));
        x += PILL_ICON + PILL_ICON_GAP;
    }
    label_->setPosition(QPointF(x, (next.height() - label_->implicitHeight()) / 2));
    label_->setSize(QSizeF(std::min(label_->implicitWidth(), next.width() - x - PILL_PAD_X), label_->implicitHeight()));
}

// IconButton

namespace {
constexpr double ICON_BUTTON_RADIUS = 10;
}

IconButton::IconButton(UiContext& ui, const QString& icon, const QString& description, QQuickItem* parent,
                       double size, double iconSize)
    : Pressable(parent), tint_(colors::OnBg) {
    setObjectName(description);
    background_ = new RoundedRect(this);
    background_->setRadius(ICON_BUTTON_RADIUS);
    icon_ = new Icon(icon, tint_, iconSize, this);
    setImplicitSize(size, size);
    setSize(QSizeF(size, size));
    enableSquish(ui.glass);
    connect(this, &Pressable::hoveredChanged, this, &IconButton::restyle);
    restyle();
}

void IconButton::setIcon(const QString& icon) { icon_->setName(icon); }

void IconButton::setTint(const QColor& tint) {
    tint_ = tint;
    restyle();
}

void IconButton::setSelected(bool selected, bool highlight) {
    selected_ = selected;
    highlight_ = highlight;
    restyle();
}

void IconButton::restyle() {
    QColor bg = Qt::transparent;
    if (selected_ && highlight_) bg = colors::Surface3;
    else if (hovered()) bg = colors::white(0.08);
    background_->setColor(bg);
    icon_->setColor(selected_ || hovered() ? colors::OnBg : tint_);
}

void IconButton::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    background_->setSize(next.size());
    centre(icon_, next.size());
}

// PlayButton

PlayButton::PlayButton(UiContext& ui, double size, QQuickItem* parent) : Pressable(parent), size_(size) {
    // Room for the 2 px it grows on hover, so hovering never moves the layout around it.
    const double box = size + 2;
    setImplicitSize(box, box);
    setSize(QSizeF(box, box));
    orb_ = new Glass(ui.chrome, ui.glass, GlassKind::Orb, size / 2, this);
    orb_->setPill(true);
    icon_ = new Icon(QStringLiteral("play_arrow"), colors::OnBg, size * 0.55, this);
    centre(icon_, QSizeF(box, box));
    grow_ = new Tween(size, [this, box](double d) {
        orb_->setSize(QSizeF(d, d));
        centre(orb_, QSizeF(box, box));
    }, this);
    grow_->jump(size);
    enableSquish(ui.glass);
    connect(this, &Pressable::hoveredChanged, this, [this](bool hovered) {
        grow_->to(hovered ? size_ + 2 : size_, motion::QUICK);
    });
    setObjectName(QStringLiteral("Play"));
}

void PlayButton::setPlaying(bool playing) {
    icon_->setName(playing ? QStringLiteral("pause") : QStringLiteral("play_arrow"));
    setObjectName(playing ? QStringLiteral("Pause") : QStringLiteral("Play"));
}

// Hairline

Hairline::Hairline(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setImplicitHeight(1);
    setHeight(1);
}

QSGNode* Hairline::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGRectangleNode*>(old);
    if (!node) {
        node = window()->createRectangleNode();
        node->setColor(colors::white(0.07));
    }
    node->setRect(boundingRect());
    return node;
}

// Switch

namespace {
constexpr double SWITCH_W = 38;
constexpr double SWITCH_H = 22;
constexpr double KNOB = 16;
constexpr double KNOB_OFF = 2;
constexpr double KNOB_ON = 18;
constexpr double KNOB_TOP = 3;
}  // namespace

Switch::Switch(UiContext&, QQuickItem* parent) : Pressable(parent) {
    setImplicitSize(SWITCH_W, SWITCH_H);
    setSize(QSizeF(SWITCH_W, SWITCH_H));
    track_ = new RoundedRect(this);
    track_->setSize(QSizeF(SWITCH_W, SWITCH_H));
    track_->setRadius(SWITCH_H / 2);
    knob_ = new RoundedRect(this);
    knob_->setSize(QSizeF(KNOB, KNOB));
    knob_->setRadius(KNOB / 2);
    colour_ = new Tween(0, [this](double t) {
        on_ = t;
        apply();
    }, this);
    slide_ = new Tween(KNOB_OFF, [this](double x) {
        knobX_ = x;
        apply();
    }, this);
    apply();
    connect(this, &Pressable::clicked, this, [this] {
        setChecked(!checked_);
        emit toggled(checked_);
    });
    // Whatever is set while the screen is being built shows at once; only later changes slide.
    QTimer::singleShot(0, this, [this] { live_ = true; });
}

void Switch::setChecked(bool checked) {
    checked_ = checked;
    setObjectName(checked ? QStringLiteral("On") : QStringLiteral("Off"));
    if (live_) {
        colour_->to(checked ? 1 : 0, motion::QUICK);
        slide_->to(checked ? KNOB_ON : KNOB_OFF, motion::MOVE);
    } else {
        colour_->jump(checked ? 1 : 0);
        slide_->jump(checked ? KNOB_ON : KNOB_OFF);
    }
}

bool Switch::checked() const { return checked_; }

void Switch::apply() {
    track_->setColor(mix(colors::Glass, colors::OnBg, on_));
    // the old UI toolkit swaps the border colour at once; only fill, knob colour and position animate.
    track_->setBorder(checked_ ? colors::OnBg : colors::OutlineStrong, 1);
    knob_->setColor(mix(colors::OnBgMuted, colors::Bg, on_));
    knob_->setPosition(QPointF(knobX_, KNOB_TOP));
}

// Segmented

namespace {
constexpr double SEGMENTED_PAD = 3;
constexpr double SEGMENT_PAD_X = 12;
constexpr double SEGMENT_PAD_Y = 5;
}  // namespace

class Segmented::Segment : public Pressable {
public:
    Segment(const QString& text, QQuickItem* parent) : Pressable(parent) {
        background_ = new RoundedRect(this);
        label_ = new Text(text, semiBold(type::detail()), colors::OnBg, this);
        label_->setPosition(QPointF(SEGMENT_PAD_X, SEGMENT_PAD_Y));
        const QSizeF size(label_->implicitWidth() + 2 * SEGMENT_PAD_X, label_->implicitHeight() + 2 * SEGMENT_PAD_Y);
        setSize(size);
        background_->setSize(size);
        background_->setRadius(size.height() / 2);
    }
    void setChosen(bool chosen) {
        background_->setColor(chosen ? colors::OnBg : QColor(Qt::transparent));
        label_->setColor(chosen ? colors::Bg : colors::OnBg);
    }

private:
    RoundedRect* background_;
    Text* label_;
};

Segmented::Segmented(UiContext&, const QStringList& options, QQuickItem* parent) : QQuickItem(parent) {
    frame_ = new RoundedRect(this);
    frame_->setBorder(colors::Outline, 1);
    for (qsizetype i = 0; i < options.size(); ++i) {
        auto* segment = new Segment(options[i], this);
        segment->setChosen(false);
        const int index = static_cast<int>(i);
        connect(segment, &Pressable::clicked, this, [this, index] {
            setSelected(index);
            emit selected(index);
        });
        segments_.push_back(segment);
    }
    double w = 2 * SEGMENTED_PAD;
    double h = 0;
    for (Segment* s : segments_) {
        w += s->width();
        h = std::max(h, s->height());
    }
    setImplicitSize(w, h + 2 * SEGMENTED_PAD);
    setSize(QSizeF(implicitWidth(), implicitHeight()));
    layout();
}

void Segmented::setSelected(int index) {
    selected_ = index;
    for (std::size_t i = 0; i < segments_.size(); ++i) segments_[i]->setChosen(static_cast<int>(i) == index);
}

void Segmented::layout() {
    frame_->setSize(size());
    frame_->setRadius(height() / 2);
    double x = SEGMENTED_PAD;
    for (Segment* s : segments_) {
        s->setPosition(QPointF(x, SEGMENTED_PAD));
        x += s->width();
    }
}

void Segmented::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    layout();
}

}  // namespace apollo::ui
