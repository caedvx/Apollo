// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

namespace apollo::ui {

class Spring;
class Tween;
class ScrollBar;

/// A vertical scroll container (port of Scrolling smoothWheel + ScrollIndicator). Put children in content();
/// it moves up as the view scrolls. Clips to its own bounds.
///
/// Coordinates: content y = 0 shows `paddingTop` below the view's top (room for the top bar and the page's glass
/// header); the last content pixel can scroll up to `paddingBottom` above the view's bottom (the player bar).
/// offset() is how far the content has moved up, 0..maxOffset().
class ScrollView : public QQuickItem {
    Q_OBJECT

public:
    /// One mouse-wheel notch (Scrolling: 96 dp).
    static constexpr double WHEEL_STEP = 96;

    explicit ScrollView(QQuickItem* parent = nullptr);

    /// Parent your items here. It is as wide as the view minus the side gutters.
    QQuickItem* content() const { return content_; }
    void setContentHeight(double height);
    double contentHeight() const { return contentHeight_; }

    void setPadding(double top, double bottom);
    double paddingTop() const { return paddingTop_; }
    double paddingBottom() const { return paddingBottom_; }
    /// Space left and right of the content (the scrollbar stays at the view's edge).
    void setGutter(double gutter);
    double gutter() const { return gutter_; }

    double offset() const { return offset_; }
    double maxOffset() const;
    /// Height of the part of the view not covered by the paddings.
    double viewportHeight() const;
    /// Moves the content so content y `y` sits at the top of the viewport (clamped). Animated glides like a wheel
    /// notch; otherwise jumps at once.
    void scrollTo(double y, bool animated = false);
    /// Glides by `dy` from wherever the glide is heading (wheel, keys).
    void scrollBy(double dy);
    /// PageUp, PageDown, Home, End (and Up/Down by a notch). True when the key was one of those.
    bool scrollKey(int key);

signals:
    /// The content moved; `offset` is the new offset().
    void scrolled(double offset);

protected:
    void wheelEvent(QWheelEvent* event) override;
    void hoverEnterEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    /// Called after the offset, size or paddings changed. Subclasses re-lay their items here.
    virtual void viewChanged() {}

private:
    friend class ScrollBar;
    void setOffset(double offset);
    void place();

    QQuickItem* content_;
    ScrollBar* bar_;
    Spring* glide_;
    double contentHeight_ = 0;
    double paddingTop_ = 0;
    double paddingBottom_ = 0;
    double gutter_ = 0;
    double offset_ = 0;
};

}  // namespace apollo::ui
