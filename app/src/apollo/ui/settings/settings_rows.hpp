// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QFont>
#include <QQuickItem>
#include <QString>
#include <QStringList>
#include <vector>

#include "apollo/ui/scene/pressable.hpp"

namespace apollo::ui {
struct UiContext;
class Icon;
class RoundedRect;
class Segmented;
class Switch;
class Text;
}  // namespace apollo::ui

/// Kept in their own namespace: names like Stack and WrapText are generic enough for another screen to want them.
namespace apollo::ui::settings {

// The pieces the Settings page is built from (SettingsScreen's private Section, Toggle, Choice, TextLink and the
// label + Segmented rows). Each sizes its own height to the width it is given.

/// Text that wraps onto as many lines as its width needs (the old UI toolkit Text without maxLines). Its implicit height
/// follows the width; its implicit width is the text on one line.
class WrapText : public QQuickItem {
    Q_OBJECT

public:
    WrapText(const QString& text, const QFont& font, const QColor& color, QQuickItem* parent = nullptr);
    void setText(const QString& text);
    const QString& text() const { return text_; }
    void setColor(const QColor& color);
    /// Height of the text laid out `width` wide.
    double heightFor(double width) const;

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void measure();

    QString text_;
    QFont font_;
    QColor color_;
};

/// A vertical stack of items, each with its own space above and below. Hidden items take no room. It sets the
/// items' widths, and its implicit height to the total, re-stacking when an item's height or visibility
/// changes.
class Stack : public QQuickItem {
    Q_OBJECT

public:
    explicit Stack(QQuickItem* parent = nullptr);
    ~Stack() override;
    /// Adds `item` at the bottom (and makes it a child). `stretch` gives it the stack's width; otherwise it keeps its
    /// implicit width, at the left (buttons, links).
    void add(QQuickItem* item, double above = 0, double below = 0, bool stretch = true);
    /// Deletes every item.
    void clear();
    bool isEmpty() const { return entries_.empty(); }
    void layout();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    struct Entry {
        QQuickItem* item;
        double above;
        double below;
        bool stretch;
    };
    std::vector<Entry> entries_;
    bool laying_ = false;
};

/// "Title" over a wrapping detail, a Switch on the right; clicking anywhere on the row flips it (Toggle).
class ToggleRow : public Pressable {
    Q_OBJECT

public:
    ToggleRow(UiContext& ui, const QString& title, const QString& detail, QQuickItem* parent = nullptr);
    void setOn(bool on);
    bool on() const;
    void setDetail(const QString& detail);
    const QString& detail() const;

signals:
    /// The user asked for `on` (the switch already shows it).
    void toggled(bool on);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    Text* title_;
    WrapText* detail_;
    Switch* switch_;
};

/// One of a list: a check mark when selected, on a glass fill, with a hover glow (Choice).
class ChoiceRow : public Pressable {
    Q_OBJECT

public:
    ChoiceRow(const QString& title, QQuickItem* parent = nullptr);
    void setSelected(bool selected);
    bool selected() const { return selected_; }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    bool selected_ = false;
    RoundedRect* fill_;
    Icon* check_;
    Text* title_;
};

/// "Title" over a wrapping detail with a Segmented choice on the right (Navigation, Now Playing, Glass).
class SegmentRow : public QQuickItem {
    Q_OBJECT

public:
    SegmentRow(UiContext& ui, const QString& title, const QString& detail, const QStringList& options,
               QQuickItem* parent = nullptr);
    void setSelected(int index);
    int selected() const { return selected_; }

signals:
    void picked(int index);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    int selected_ = -1;
    Text* title_;
    WrapText* detail_;
    Segmented* segmented_;
};

/// A small muted text that acts as a link (TextLink): "Disconnect MusicBrainz".
class TextLink : public Pressable {
    Q_OBJECT

public:
    explicit TextLink(const QString& label, QQuickItem* parent = nullptr);
    QString label() const;

private:
    Text* label_;
};

}  // namespace apollo::ui::settings
