// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/scene/pressable.hpp"

#include <QCursor>
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QQuickTransform>

#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

namespace apollo::ui {

/// Scales an item about its centre by different amounts across and down (QQuickItem::setScale is uniform).
class SquishTransform : public QQuickTransform {
public:
    SquishTransform(QQuickItem* item) : QQuickTransform(item), item_(item) {}
    void set(double x, double y) {
        x_ = x;
        y_ = y;
        update();
    }
    void applyTo(QMatrix4x4* matrix) const override {
        const float cx = static_cast<float>(item_->width() / 2);
        const float cy = static_cast<float>(item_->height() / 2);
        matrix->translate(cx, cy);
        matrix->scale(static_cast<float>(x_), static_cast<float>(y_));
        matrix->translate(-cx, -cy);
    }

private:
    QQuickItem* item_;
    double x_ = 1;
    double y_ = 1;
};

Pressable::Pressable(QQuickItem* parent) : QQuickItem(parent) {
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setCursor(Qt::PointingHandCursor);
}

void Pressable::setEnabled(bool enabled) {
    QQuickItem::setEnabled(enabled);
    setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (!enabled) {
        setHovered(false);
        setPressed(false);
    }
}

void Pressable::enableSquish(GlassPrefs& prefs) {
    if (squish_) return;
    squishPrefs_ = &prefs;
    squish_ = new SquishTransform(this);
    squish_->appendToItem(this);
    auto apply = [this] { squish_->set(squishX_ ? squishX_->value() : 1, squishY_ ? squishY_->value() : 1); };
    squishX_ = new Spring(1, springs::press(prefs.liquid()), [apply](double) { apply(); }, this);
    squishY_ = new Spring(1, springs::press(prefs.liquid()), [apply](double) { apply(); }, this);
    connect(this, &Pressable::pressedChanged, this, [this](bool pressed) {
        double sx = 1;
        double sy = 1;
        if (pressed) {
            switch (squishPrefs_->style()) {
                case GlassStyle::Frosted: sx = 0.94; sy = 0.94; break;
                case GlassStyle::Balanced: sx = 0.92; sy = 0.9; break;
                case GlassStyle::Liquid: sx = 0.86; sy = 0.8; break;
            }
        }
        squishX_->setSpec(springs::press(squishPrefs_->liquid()));
        squishY_->setSpec(springs::press(squishPrefs_->liquid()));
        squishX_->to(sx);
        squishY_->to(sy);
    });
}

void Pressable::hoverEnterEvent(QHoverEvent*) { setHovered(true); }
void Pressable::hoverLeaveEvent(QHoverEvent*) { setHovered(false); }

void Pressable::mousePressEvent(QMouseEvent* event) {
    setPressed(true);
    event->accept();
}

void Pressable::mouseReleaseEvent(QMouseEvent* event) {
    const bool inside = contains(event->position());
    setPressed(false);
    if (inside) emit clicked();
}

void Pressable::mouseUngrabEvent() { setPressed(false); }

void Pressable::setHovered(bool hovered) {
    if (hovered_ == hovered) return;
    hovered_ = hovered;
    emit hoveredChanged(hovered);
}

void Pressable::setPressed(bool pressed) {
    if (pressed_ == pressed) return;
    pressed_ = pressed;
    emit pressedChanged(pressed);
}

}  // namespace apollo::ui
