// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QString>
#include <functional>
#include <string>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo::ui {

struct PageEnv;
struct UiContext;
class Glass;
class PillButton;
class Pressable;
class RoundedRect;
class Text;
class TextField;
class Tween;

/// A small modal panel in the middle of the window, as the old app's AlertDialog: the window dimmed behind it, a title,
/// the content, then the buttons at the bottom right. A click outside the panel or Escape closes it; so does a
/// button, after it has done its thing. Deletes itself once closed.
class Dialog : public QQuickItem {
    Q_OBJECT

public:
    /// Opens over the window `anchor` is in, `width` wide (Material keeps dialogs between 280 and 560). Null when
    /// `anchor` has no window.
    static Dialog* open(UiContext& ui, QQuickItem* anchor, const QString& title, double width);

    /// Parent the content here and set its height; it is as wide as the panel minus the padding.
    QQuickItem* body() const { return body_; }
    /// Adds a button to the row at the bottom, left to right.
    PillButton* addButton(const QString& text, bool primary);
    /// Lays the panel out again after the body changed height.
    void relayout();

    void close();
    bool closing() const { return closing_; }
    QString title() const;
    /// The panel's rectangle in window coordinates (tests).
    QRectF panelRect() const;

signals:
    void closed();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    Dialog(UiContext& ui, QQuickItem* root, const QString& title, double width);

    UiContext& ui_;
    double width_;
    RoundedRect* scrim_;
    Glass* panel_;
    Text* title_;
    QQuickItem* body_;
    QQuickItem* buttons_;
    Tween* shown_;
    bool closing_ = false;
};

/// Asks for a name (Collections NameDialog): a field holding `initial`, Cancel and `action`. `done` gets the
/// trimmed name; a blank one does nothing. Enter confirms.
Dialog* openNameDialog(UiContext& ui, QQuickItem* anchor, const QString& title, const QString& action,
                       const QString& initial, std::function<void(const QString& name)> done);

/// Adds songs to a playlist (LibraryWidgets AddToPlaylistDialog): every playlist with its song count, one click
/// adds to it; or a new playlist made with them. Writes go through `env.library`.
Dialog* openAddToPlaylist(PageEnv& env, QQuickItem* anchor, std::vector<std::string> songIds);

/// The add-to-playlist dialog's title: "Add to playlist", or "Add 3 songs to playlist".
QString addToPlaylistTitle(std::size_t songs);

}  // namespace apollo::ui
