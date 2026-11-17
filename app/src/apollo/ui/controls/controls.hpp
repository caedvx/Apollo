// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QString>
#include <QStringList>

#include "apollo/ui/scene/pressable.hpp"

class QQuickTextInput;

namespace apollo::ui {

struct UiContext;
class Icon;
class Text;
class RoundedRect;
class Glass;
class Tween;

// Apollo's own controls (port of shared-ui theme/Controls). No stock controls anywhere. Each takes the
// UiContext for glass and squish, sizes itself (implicit size) and emits plain signals.

/// Thin 3 px track that thickens to 5 px with a 6 px-radius thumb on hover or drag; click or drag anywhere to set.
class ThinSlider : public QQuickItem {
    Q_OBJECT
public:
    explicit ThinSlider(UiContext& ui, QQuickItem* parent = nullptr);
    void setValue(double value);  // 0..1
    double value() const;
    void setColors(const QColor& active, const QColor& track);
signals:
    void moved(double value);      // while dragging
    void committed(double value);  // on release or click
};

/// Pill button: primary = white with black text, secondary = hairline outline. Optional leading icon.
class PillButton : public Pressable {
    Q_OBJECT
public:
    PillButton(UiContext& ui, const QString& text, bool primary, const QString& icon = {}, QQuickItem* parent = nullptr);
    void setText(const QString& text);
    void setColors(const QColor& container, const QColor& content);
};

/// 36 px square (10 px radius) icon button with a glass hover; `selected` shows Surface3.
class IconButton : public Pressable {
    Q_OBJECT
public:
    IconButton(UiContext& ui, const QString& icon, const QString& description, QQuickItem* parent = nullptr,
               double size = 36, double iconSize = 20);
    void setIcon(const QString& icon);
    void setTint(const QColor& tint);
    void setSelected(bool selected, bool highlight = true);
};

/// The round play/pause button: a glass orb over the backdrop, growing 2 px on hover.
class PlayButton : public Pressable {
    Q_OBJECT
public:
    explicit PlayButton(UiContext& ui, double size = 38, QQuickItem* parent = nullptr);
    void setPlaying(bool playing);
};

/// 1 px rule, white 7 %.
class Hairline : public QQuickItem {
    Q_OBJECT
public:
    explicit Hairline(QQuickItem* parent = nullptr);
};

/// On: white track, black knob. Off: glass track, muted knob. 38×22, slides on the house curve.
class Switch : public Pressable {
    Q_OBJECT
public:
    explicit Switch(UiContext& ui, QQuickItem* parent = nullptr);
    void setChecked(bool checked);
    bool checked() const;
signals:
    void toggled(bool checked);
};

/// Compact number entry: 32 px glass box with a muted unit; emits only valid finite numbers (',' accepted as '.').
class NumberBox : public QQuickItem {
    Q_OBJECT
public:
    NumberBox(UiContext& ui, const QString& unit, QQuickItem* parent = nullptr);
    void setValue(double value);
signals:
    void valueEdited(double value);
};

/// Pill-shaped segmented choice; the selected segment is white with black text.
class Segmented : public QQuickItem {
    Q_OBJECT
public:
    Segmented(UiContext& ui, const QStringList& options, QQuickItem* parent = nullptr);
    void setSelected(int index);
signals:
    void selected(int index);
};

/// Single-line text entry on a glass field (login, search). Uses Qt's private text input for editing, IME and
/// selection; `password` masks it.
class TextField : public QQuickItem {
    Q_OBJECT
public:
    TextField(UiContext& ui, const QString& placeholder, bool password = false, QQuickItem* parent = nullptr);
    QString text() const;
    void setText(const QString& text);
    void focusField();
signals:
    void edited(const QString& text);
    void submitted();
};

}  // namespace apollo::ui
