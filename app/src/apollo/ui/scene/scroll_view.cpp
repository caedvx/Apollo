// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/scroll_view.hpp"

#include <QMouseEvent>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {
// Scrolling: a critically damped spring, so retargeting mid-glide keeps its velocity.
constexpr SpringSpec GLIDE{1.0, 260};
// Scrolling.old-runtime ScrollbarStyle.
constexpr double BAR_THICKNESS = 6;
constexpr double BAR_MARGIN = 3;
constexpr double BAR_INSET_Y = 6;
constexpr double BAR_MIN_HEIGHT = 40;
constexpr double BAR_REST_ALPHA = 0.14;
constexpr double BAR_HOVER_ALPHA = 0.4;
/// How long the bar stays after the last scroll.
constexpr int BAR_LINGER_MS = 900;
}  // namespace

/// The overlay scrollbar: a 6 px pill at the right edge that shows while scrolling or hovered, brightens under the
/// pointer and can be dragged. Its item is a slightly wider strip so it is easy to hit.
class ScrollBar : public QQuickItem {
public:
    explicit ScrollBar(ScrollView* view) : QQuickItem(view), view_(view) {
        setAcceptHoverEvents(true);
        setAcceptedMouseButtons(Qt::LeftButton);
        setZ(10);
        thumb_ = new RoundedRect(this);
        thumb_->setRadius(BAR_THICKNESS / 2);
        shown_ = new Tween(0, [this](double v) { setOpacity(v); }, this);
        setOpacity(0);
        brightness_ = new Tween(BAR_REST_ALPHA, [this](double a) { thumb_->setColor(colors::white(a)); }, this);
        thumb_->setColor(colors::white(BAR_REST_ALPHA));
        linger_.setSingleShot(true);
        connect(&linger_, &QTimer::timeout, this, [this] {
            if (!hovered_ && !dragging_ && !viewHovered_) shown_->to(0, motion::MOVE);
        });
    }

    /// Shows the bar for a moment (scrolling) or for as long as the pointer is over the view.
    void reveal() {
        if (view_->maxOffset() <= 0) return;
        shown_->to(1, motion::QUICK);
        linger_.start(BAR_LINGER_MS);
    }
    void setViewHovered(bool hovered) {
        viewHovered_ = hovered;
        if (hovered) reveal();
        else linger_.start(BAR_LINGER_MS);
    }

    void place() {
        const double top = view_->paddingTop() + BAR_INSET_Y;
        const double track = std::max(0.0, view_->height() - view_->paddingBottom() - BAR_INSET_Y - top);
        setPosition(QPointF(view_->width() - BAR_THICKNESS - BAR_MARGIN * 2, top));
        setSize(QSizeF(BAR_THICKNESS + BAR_MARGIN * 2, track));
        const double max = view_->maxOffset();
        setVisible(max > 0);
        if (max <= 0) return;
        const double viewport = view_->viewportHeight();
        thumbHeight_ = std::min(track, std::max(BAR_MIN_HEIGHT, track * viewport / (viewport + max)));
        const double y = (track - thumbHeight_) * view_->offset() / max;
        thumb_->setPosition(QPointF(BAR_MARGIN, y));
        thumb_->setSize(QSizeF(BAR_THICKNESS, thumbHeight_));
    }

protected:
    void hoverEnterEvent(QHoverEvent*) override {
        hovered_ = true;
        brightness_->to(BAR_HOVER_ALPHA, motion::QUICK);
        reveal();
    }
    void hoverLeaveEvent(QHoverEvent*) override {
        hovered_ = false;
        if (!dragging_) brightness_->to(BAR_REST_ALPHA, motion::QUICK);
        linger_.start(BAR_LINGER_MS);
    }
    void mousePressEvent(QMouseEvent* event) override {
        const double y = event->position().y();
        const double thumbY = thumb_->y();
        // Grabbing the thumb keeps the point under the pointer; a press on the track centres the thumb there first.
        grab_ = (y >= thumbY && y <= thumbY + thumbHeight_) ? y - thumbY : thumbHeight_ / 2;
        dragging_ = true;
        dragTo(y);
        event->accept();
    }
    void mouseMoveEvent(QMouseEvent* event) override { dragTo(event->position().y()); }
    void mouseReleaseEvent(QMouseEvent*) override { endDrag(); }
    void mouseUngrabEvent() override { endDrag(); }

private:
    void dragTo(double y) {
        const double room = height() - thumbHeight_;
        if (room <= 0) return;
        const double fraction = std::clamp((y - grab_) / room, 0.0, 1.0);
        view_->scrollTo(fraction * view_->maxOffset());
    }
    void endDrag() {
        dragging_ = false;
        if (!hovered_) brightness_->to(BAR_REST_ALPHA, motion::QUICK);
        linger_.start(BAR_LINGER_MS);
    }

    ScrollView* view_;
    RoundedRect* thumb_;
    Tween* shown_;
    Tween* brightness_;
    QTimer linger_;
    double thumbHeight_ = 0;
    double grab_ = 0;
    bool hovered_ = false;
    bool viewHovered_ = false;
    bool dragging_ = false;
};

ScrollView::ScrollView(QQuickItem* parent) : QQuickItem(parent) {
    setClip(true);
    setAcceptHoverEvents(true);
    setFlag(ItemIsFocusScope);
    content_ = new QQuickItem(this);
    bar_ = new ScrollBar(this);
    glide_ = new Spring(0, GLIDE, [this](double y) { setOffset(y); }, this);
}

void ScrollView::setContentHeight(double height) {
    if (height == contentHeight_) return;
    contentHeight_ = height;
    if (offset_ > maxOffset()) glide_->jump(maxOffset());
    place();
}

void ScrollView::setPadding(double top, double bottom) {
    if (top == paddingTop_ && bottom == paddingBottom_) return;
    paddingTop_ = top;
    paddingBottom_ = bottom;
    if (offset_ > maxOffset()) glide_->jump(maxOffset());
    place();
}

void ScrollView::setGutter(double gutter) {
    if (gutter == gutter_) return;
    gutter_ = gutter;
    place();
}

double ScrollView::viewportHeight() const { return std::max(0.0, height() - paddingTop_ - paddingBottom_); }

double ScrollView::maxOffset() const { return std::max(0.0, contentHeight_ - viewportHeight()); }

void ScrollView::scrollTo(double y, bool animated) {
    const double target = std::clamp(y, 0.0, maxOffset());
    if (animated) {
        if (glide_->state() != QAbstractAnimation::Running) glide_->jump(offset_);
        glide_->to(target);
    } else {
        glide_->jump(target);
    }
}

void ScrollView::scrollBy(double dy) {
    // A glide already under way continues from where it was heading, so fast notches add up.
    const double from = glide_->state() == QAbstractAnimation::Running ? glide_->target() : offset_;
    scrollTo(from + dy, true);
}

bool ScrollView::scrollKey(int key) {
    const double page = std::max(WHEEL_STEP, viewportHeight() * 0.9);
    switch (key) {
        case Qt::Key_PageDown: scrollBy(page); return true;
        case Qt::Key_PageUp: scrollBy(-page); return true;
        case Qt::Key_Down: scrollBy(WHEEL_STEP); return true;
        case Qt::Key_Up: scrollBy(-WHEEL_STEP); return true;
        case Qt::Key_Home: scrollTo(0, true); return true;
        case Qt::Key_End: scrollTo(maxOffset(), true); return true;
        default: return false;
    }
}

void ScrollView::wheelEvent(QWheelEvent* event) {
    const QPoint pixels = event->pixelDelta();
    if (!pixels.isNull() && event->phase() != Qt::NoScrollPhase) {
        // A touchpad reports how far the fingers moved: follow them directly.
        scrollTo(offset_ - pixels.y());
    } else {
        // Wheel notches come as whole steps (120 units); smaller fractions get half weight (Scrolling).
        const double notches = event->angleDelta().y() / 120.0;
        if (notches == 0) {
            event->ignore();
            return;
        }
        const double distance = std::abs(notches) >= 1 ? notches * WHEEL_STEP : notches * WHEEL_STEP * 0.5;
        scrollBy(-distance);
    }
    event->accept();
}

void ScrollView::hoverEnterEvent(QHoverEvent*) { bar_->setViewHovered(true); }

void ScrollView::hoverLeaveEvent(QHoverEvent*) { bar_->setViewHovered(false); }

void ScrollView::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (offset_ > maxOffset()) glide_->jump(maxOffset());
    place();
}

void ScrollView::setOffset(double offset) {
    offset = std::clamp(offset, 0.0, maxOffset());
    if (offset == offset_) return;
    offset_ = offset;
    place();
    bar_->reveal();
    emit scrolled(offset_);
}

void ScrollView::place() {
    // Whole pixels keep text and hairlines crisp while gliding.
    content_->setPosition(QPointF(gutter_, std::round(paddingTop_ - offset_)));
    content_->setSize(QSizeF(std::max(0.0, width() - gutter_ * 2), contentHeight_));
    bar_->place();
    viewChanged();
}

}  // namespace apollo::ui
