// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QString>
#include <QStringList>
#include <functional>
#include <vector>

namespace apollo::ui {

struct UiContext;
class PillButton;
class Pressable;
class RoundedRect;
class Text;
class TextField;
class Tween;

/// A small modal over the whole window, like the Material AlertDialog the old app uses: a dim scrim, a Surface2 panel
/// with a title, content and buttons on the right. A click on the scrim or Escape dismisses it. Deletes itself once
/// closed.
class EqDialog : public QQuickItem {
    Q_OBJECT

public:
    void close();
    /// The panel's rectangle in window coordinates (tests).
    QRectF panelRect() const;

signals:
    void closed();

protected:
    EqDialog(UiContext& ui, QQuickItem* root, const QString& title);

    /// Parent the content here and set its implicitHeight; it is as wide as the panel's inside.
    QQuickItem* content() const { return content_; }
    /// Buttons sit right to left in the order added, so add the confirm button first.
    PillButton* addButton(const QString& text, bool primary);
    /// Call after the content's height changes.
    void layout();

    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

    UiContext& ui_;

private:
    RoundedRect* scrim_;
    RoundedRect* panel_;
    Text* title_;
    QQuickItem* content_;
    std::vector<PillButton*> buttons_;
    Tween* shown_;
    bool closing_ = false;
};

/// "Rename profile": one name field, Rename and Cancel.
class RenameDialog : public EqDialog {
    Q_OBJECT

public:
    /// Opens over the window `anchor` is in; `rename` gets the trimmed name.
    static RenameDialog* open(UiContext& ui, QQuickItem* anchor, const QString& name,
                              std::function<void(const QString&)> rename);

    TextField* field() const { return field_; }
    void confirm();

private:
    RenameDialog(UiContext& ui, QQuickItem* root, const QString& name, std::function<void(const QString&)> rename);

    TextField* field_;
    std::function<void(const QString&)> rename_;
};

/// "Import EQ profile": a name and the export's text. Qt Quick has no multi-line text entry without more private
/// API, so the text comes from the clipboard: click the box or press Ctrl+V, and its lines show in the box.
class ImportDialog : public EqDialog {
    Q_OBJECT

public:
    /// `importer` gets (name, text) and says whether the text was an export; the dialog closes when it was and shows
    /// what went wrong when it wasn't.
    using Importer = std::function<bool(const QString& name, const QString& text)>;
    static ImportDialog* open(UiContext& ui, QQuickItem* anchor, Importer importer);

    void setText(const QString& text);
    const QString& text() const { return text_; }
    TextField* nameField() const { return name_; }
    bool failed() const;
    void pasteClipboard();
    void confirm();

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    ImportDialog(UiContext& ui, QQuickItem* root, Importer importer);
    void showText();

    Importer import_;
    QString text_;
    TextField* name_;
    Pressable* area_;
    RoundedRect* areaFrame_;
    Text* hint_;
    Text* howTo_;
    std::vector<Text*> lines_;
    Text* error_;
};

}  // namespace apollo::ui
