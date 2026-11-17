// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

namespace apollo::ui {

class GlassPrefs;
class Spring;
class SquishTransform;

/// Base for anything clickable: tracks hover and press, shows a pointing-hand cursor, and emits clicked() when a
/// left press is released inside. Subclasses redraw in hoveredChanged/pressedChanged.
class Pressable : public QQuickItem {
    Q_OBJECT

public:
    explicit Pressable(QQuickItem* parent = nullptr);

    bool hovered() const { return hovered_; }
    bool pressed() const { return pressed_; }
    void setEnabled(bool enabled);
    /// Squish on press, as hard as the current GlassStyle allows, springing back on release.
    void enableSquish(GlassPrefs& prefs);

signals:
    void clicked();
    void hoveredChanged(bool hovered);
    void pressedChanged(bool pressed);

protected:
    void hoverEnterEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;

private:
    void setHovered(bool hovered);
    void setPressed(bool pressed);

    bool hovered_ = false;
    bool pressed_ = false;
    GlassPrefs* squishPrefs_ = nullptr;
    SquishTransform* squish_ = nullptr;
    Spring* squishX_ = nullptr;
    Spring* squishY_ = nullptr;
};

}  // namespace apollo::ui
