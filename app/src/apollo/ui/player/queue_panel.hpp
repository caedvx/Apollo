// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QString>

#include "apollo/model/models.hpp"
#include "apollo/services/api/player_state.hpp"
#include "apollo/ui/library/widgets.hpp"

namespace apollo::services {
class PlayerActions;
}

namespace apollo::ui {

struct UiContext;
class CoverImage;
class Glass;
class HoverBackground;
class Icon;
class RoundedRect;
class Text;
class VirtualList;

// The queue's pure rules (port of player/Player remaining() and the QueuePanel header), kept apart from the items
// so tests can check them without a window.
namespace queue {

/// Queue position of the first upcoming song: the one after the current (as in the old app, after position 0 when nothing
/// is current). Songs already played stay in the queue but are not shown.
int firstUpcoming(const services::PlayerState& state);
/// How many songs come after the current one.
int upcomingCount(const services::PlayerState& state);
/// Time left in the queue from the current song on, rounded up to whole minutes: "42 min", "1 h 5 min".
QString remaining(const services::PlayerState& state);
/// The line under "Up next": "Mix from …" and "N songs · time left", whichever apply, joined by " · ".
QString subtitle(const services::PlayerState& state);

}  // namespace queue

/// One upcoming song (Player QueueRow): 40 px cover, title over artist, duration in Geist Mono, a soft hover.
/// clicked() jumps to it; a right click offers "Instant mix". As a tile it sits on its own piece of glass.
class QueueRow : public ContextPressable {
    Q_OBJECT

public:
    static constexpr double HEIGHT = 52;
    /// The row on a glass tile, 4 px in from its edge.
    static constexpr double TILE_PAD = 4;
    static constexpr double TILE_HEIGHT = HEIGHT + 2 * TILE_PAD;

    QueueRow(UiContext& ui, QQuickItem* parent = nullptr);
    /// `queueIndex` is the song's position in the whole queue, what PlayerActions::jumpTo takes.
    void setSong(const Song& song, int queueIndex);
    const Song& song() const { return song_; }
    int queueIndex() const { return queueIndex_; }
    void setTile(bool tile);
    bool tile() const { return tile_; }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    UiContext& ui_;
    Song song_;
    int queueIndex_ = -1;
    bool tile_ = false;
    Glass* glass_ = nullptr;
    HoverBackground* hover_;
    CoverImage* cover_;
    Text* title_;
    Text* artist_;
    Text* duration_;
};

/// What plays next (port of player/Player QueuePanel): "Up next" with the songs left and time left, the current
/// song on a lit card (optional: Now Playing has it on screen already), then the upcoming songs as a virtual list.
/// Follows PlayerActions::stateChanged and scrolls back to the top whenever the current song changes. Fills the size
/// it is given; draws no background (the queue drawer and Now Playing put it on glass), except as tiles: each upcoming
/// song is then its own piece of glass, 8 px apart (Now Playing's Spread layout, straight on the art).
class QueuePanel : public QQuickItem {
    Q_OBJECT

public:
    QueuePanel(UiContext& ui, services::PlayerActions& player, bool showCurrent = true, QQuickItem* parent = nullptr);

    /// Scrolls the list back to the song right after the current one (when the drawer opens).
    void scrollToCurrent(bool animated);
    VirtualList* list() const { return list_; }
    /// the old app's `tiles`: the upcoming songs as glass tiles.
    void setTiles(bool tiles);
    bool tiles() const { return tiles_; }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;

private:
    void onState();

    UiContext& ui_;
    services::PlayerActions& player_;
    services::PlayerState state_;
    bool showCurrent_;
    bool tiles_ = false;

    Text* title_;
    Text* subtitle_;
    RoundedRect* card_;
    CoverImage* cardCover_;
    Icon* cardMark_;
    Text* cardLabel_;
    Text* cardTitle_;
    Text* cardArtist_;
    Text* empty_[2];
    VirtualList* list_;
};

}  // namespace apollo::ui
