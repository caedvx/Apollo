// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QString>
#include <QStringList>
#include <vector>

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

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void hoverEnterEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;

private:
    void setActive(bool hovered, bool dragging);
    void dragTo(double x);
    void layout();

    double value_ = 0;
    bool hovered_ = false;
    bool dragging_ = false;
    double thickness_ = 3;
    RoundedRect* track_;
    RoundedRect* fill_;
    RoundedRect* thumb_;
    Tween* grow_;
};

/// Pill button: primary = white with black text, secondary = hairline outline. Optional leading icon.
class PillButton : public Pressable {
    Q_OBJECT
public:
    PillButton(UiContext& ui, const QString& text, bool primary, const QString& icon = {}, QQuickItem* parent = nullptr);
    void setText(const QString& text);
    void setColors(const QColor& container, const QColor& content);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void restyle();
    void measure();

    bool primary_;
    QColor container_;
    QColor content_;
    RoundedRect* background_;
    Icon* icon_ = nullptr;
    Text* label_;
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

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void restyle();

    QColor tint_;
    bool selected_ = false;
    bool highlight_ = true;
    RoundedRect* background_;
    Icon* icon_;
};

/// The round play/pause button: a glass orb over the backdrop, growing 2 px on hover.
class PlayButton : public Pressable {
    Q_OBJECT
public:
    explicit PlayButton(UiContext& ui, double size = 38, QQuickItem* parent = nullptr);
    void setPlaying(bool playing);

private:
    double size_;
    Glass* orb_;
    Icon* icon_;
    Tween* grow_;
};

/// 1 px rule, white 7 %.
class Hairline : public QQuickItem {
    Q_OBJECT
public:
    explicit Hairline(QQuickItem* parent = nullptr);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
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

private:
    void apply();

    bool checked_ = false;
    /// Changes made while the switch is being built jump; later ones animate.
    bool live_ = false;
    double on_ = 0;    // 0 off .. 1 on: the colours
    double knobX_ = 2;
    RoundedRect* track_;
    RoundedRect* knob_;
    Tween* colour_;
    Tween* slide_;
};

/// Compact number entry: 32 px glass box with a muted unit; emits only valid finite numbers (',' accepted as '.').
class NumberBox : public QQuickItem {
    Q_OBJECT
public:
    NumberBox(UiContext& ui, const QString& unit, QQuickItem* parent = nullptr);
    void setValue(double value);
signals:
    void valueEdited(double value);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    RoundedRect* background_;
    QQuickTextInput* input_;
    Text* unit_;
};

/// Pill-shaped segmented choice; the selected segment is white with black text.
class Segmented : public QQuickItem {
    Q_OBJECT
public:
    Segmented(UiContext& ui, const QStringList& options, QQuickItem* parent = nullptr);
    void setSelected(int index);
signals:
    void selected(int index);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    class Segment;
    void layout();

    int selected_ = -1;
    RoundedRect* frame_;
    std::vector<Segment*> segments_;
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
    /// No box and no padding, text in `font` (the old app's bare BasicTextField, as on Search's header). The placeholder
    /// uses the same font at medium weight.
    void setBare(const QFont& font);
signals:
    void edited(const QString& text);
    void submitted();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void restyle();
    void polishGeometry();

    RoundedRect* background_;
    QQuickTextInput* input_;
    Text* placeholder_;
    double pad_;
};

}  // namespace apollo::ui
