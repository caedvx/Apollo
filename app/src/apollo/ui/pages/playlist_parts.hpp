// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QString>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/widgets.hpp"

namespace apollo::ui {

namespace cd {
class JewelCase;
}

struct PageEnv;
struct UiContext;
class Glass;
class Page;
class Text;
class Tween;

// Pieces shared by the Playlists, Playlist and Favourites pages (CollectionPages).

/// The row inside a page's glass header (CollectionPages GlassHeader content): a big title over a muted detail on
/// the left, controls on the right, 14 px padding all round. Its implicit height follows the content; the shell sets
/// its width.
class CollectionHeader : public QQuickItem {
    Q_OBJECT

public:
    /// A control on the right and the space left after it (before the next one, or the header's edge).
    struct Trailing {
        QQuickItem* item;
        double gapAfter = 0;
    };

    explicit CollectionHeader(const QString& title, QQuickItem* parent = nullptr);

    void setDetail(const QString& detail);
    /// The controls shown on the right, left to right; controls parented here but not listed are hidden.
    void setTrailing(std::vector<Trailing> items);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    Text* title_;
    Text* detail_;
    std::vector<Trailing> trailing_;
};

/// Hands `header` to the shell's glass header when there is a shell. Otherwise (tests, demos without a shell) puts it
/// at the top of `page` and returns true: the page then adds its height to chromeTop() itself.
bool placeHeader(PageEnv& env, Page* page, CollectionHeader* header);

/// Room the page's own header takes (0 when the shell holds it).
double ownHeaderHeight(const CollectionHeader* header, bool own);

/// The one-line message a page shows while it has nothing else: an error ("Couldn't load this: …", Pages
/// Loaded.show) or an empty list. Centred in its parent's area below `top`.
class PageNote : public QQuickItem {
    Q_OBJECT

public:
    explicit PageNote(QQuickItem* parent = nullptr);
    void show(const QString& text);
    void hide() { show({}); }
    const QString& text() const;
    /// The area to centre in: the parent minus `top` and `bottom`.
    void place(double top, double bottom);

private:
    Text* text_;
    double top_ = 0;
    double bottom_ = 0;
};

/// Fades a page's content in when it first arrives instead of popping in one frame (Pages Loaded.show: MOVE).
void fadeIn(QQuickItem* content, Tween*& tween);

/// "12 songs · 48:31" (CollectionPages: count and the summed length).
QString songsAndLength(int count, int seconds);

/// A playlist dressed as a CD (CollectionPages Playlist.asCase): its cover in a case, its owner where an album's
/// artist would be, like a burned mix.
Album playlistCase(const Playlist& playlist);

/// A playlist in the Playlists grid (CollectionPages PlaylistsScreen): a glass card (22 px corners) holding the
/// playlist as a jewel case facing you, its name and "N songs · length" under it. clicked() opens it; right click
/// asks for the playlist menu.
class PlaylistCard : public ContextPressable {
    Q_OBJECT

public:
    explicit PlaylistCard(UiContext& ui, QQuickItem* parent = nullptr);

    void setPlaylist(const Playlist& playlist);
    const Playlist& playlist() const { return playlist_; }
    cd::JewelCase* jewelCase() const { return case_; }

    /// Height of a card `width` wide, for VirtualGrid::setTileHeight.
    static double heightFor(double width);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    Playlist playlist_;
    Glass* glass_;
    cd::JewelCase* case_;
    Text* name_;
    Text* detail_;
};

/// The playing song's id, or empty.
std::string playingSongId(const PageEnv& env);

/// What the playlist card's right-click menu offers: play, shuffle, play next, add to queue (the songs load first).
std::vector<MenuEntry> playlistMenu(PageEnv& env, const Playlist& playlist);

/// Plays `songs` from `index`; with `shuffle` they are played in a random order from the first.
void playSongs(PageEnv& env, const std::vector<Song>& songs, int index, bool shuffle = false);

}  // namespace apollo::ui
