// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointF>
#include <QQuickItem>
#include <QString>
#include <functional>
#include <string>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo::ui {

struct UiContext;
struct PageEnv;
class Glass;
class Tween;

/// One row of a context menu: a Material icon name (may be empty), the label and what it does.
struct MenuEntry {
    QString icon;
    QString label;
    std::function<void()> action;
};

/// A small menu on dense glass at the pointer (MixMenu ContextMenuPopup). It covers the whole window so a click
/// anywhere outside closes it (and does nothing else), as does Escape; choosing a row closes it, then runs the row.
/// Deletes itself once closed.
class ContextMenu : public QQuickItem {
    Q_OBJECT

public:
    /// Opens over the window `anchor` is in, with its top-left corner at `scenePos` (moved to stay inside).
    static ContextMenu* open(UiContext& ui, QQuickItem* anchor, QPointF scenePos, std::vector<MenuEntry> entries);

    void close();
    /// The panel's rectangle in window coordinates (tests).
    QRectF panelRect() const;

signals:
    void closed();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    ContextMenu(UiContext& ui, QQuickItem* root, QPointF scenePos, std::vector<MenuEntry> entries);

    Glass* panel_;
    Tween* shown_;
    bool closing_ = false;
};

// What the library's right-click menus offer (Library albumMenuItems, LibraryWidgets songMenu, ArtistTile),
// plus going to a song's album or artist. Actions talk to the player, the library and the shell through `env`.
namespace menus {
std::vector<MenuEntry> forSong(PageEnv& env, const Song& song);
std::vector<MenuEntry> forAlbum(PageEnv& env, const Album& album);
std::vector<MenuEntry> forArtist(PageEnv& env, const Artist& artist);
}  // namespace menus

/// Plays an album from its first track (Pages rememberPlayAlbum).
void playAlbum(PageEnv& env, const std::string& albumId);

}  // namespace apollo::ui
