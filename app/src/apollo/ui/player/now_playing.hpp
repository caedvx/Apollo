// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QTimer>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

#include "apollo/services/api/player_state.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/player/playback_clock.hpp"

namespace apollo::services {
class PlayerActions;
}

namespace apollo::ui {

class AmbientCover;
class Backdrop;
class CoverImage;
class Glass;
class IconButton;
class PillButton;
class PlayButton;
class QueuePanel;
class Text;
class ThinSlider;
class NowPlayingTab;
class RoundedRect;
class Tween;

namespace player {
class RatingStars;
}
namespace lyrics {
class LyricsFeed;
class LyricsView;
}  // namespace lyrics

/// How Now Playing lays out (Player NowPlayingLayout): the controls on a glass card beside a glass side panel, or
/// open, the words and controls straight on the art with no panel glass.
enum class NowPlayingLayout { Card, Spread };

/// Config's `nowPlaying` string: "Spread", anything else is Card.
NowPlayingLayout parseNowPlayingLayout(const std::string& name);

/// The Now Playing screen (port of player/Player NowPlaying): the playing cover glowing behind everything, a back
/// button, the big art, and the title, artist · album, heart and stars, seek bar, volume, transport, Mix this and the
/// audio-path badge, on one glass card (Card) or straight on the art (Spread). On the right the side panel shows Up
/// next or the Focus lyrics; expanded, the lyrics spread over the whole window while the rest fades away. Its glass
/// bends its own art, not the dimmer library backdrop. Follows PlayerActions::stateChanged.
///
/// The art area is artSlot(): the 3D case and disc go there; until then it holds the cover.
class NowPlaying : public QQuickItem {
    Q_OBJECT

public:
    NowPlaying(UiContext& ui, services::PlayerActions& player, QQuickItem* parent = nullptr);
    ~NowPlaying() override;

    void setLayout(NowPlayingLayout layout);
    NowPlayingLayout layout() const { return layout_; }

    /// Which tab the side panel shows.
    void setLyrics(bool show);
    bool showingLyrics() const { return lyrics_; }
    /// Expanded lyrics fill the window (a fade-through: what leaves is gone before anything arrives).
    void setLyricsExpanded(bool expanded);
    bool lyricsExpanded() const { return expanded_; }
    /// Where the lyrics come from; may be null (no lyrics for any song).
    void setLyricsFeed(lyrics::LyricsFeed* feed);

    QueuePanel* queue() const { return queue_; }
    lyrics::LyricsView* lyricsView() const { return lyricsView_; }
    /// The box the case and disc fill, between the back button and the controls. Children are kept centred by them.
    QQuickItem* artSlot() const { return artSlot_; }

signals:
    /// The back button: return to the library.
    void closeRequested();
    /// A side-panel tab was picked: true for Lyrics, false for Up next.
    void lyricsRequested(bool show);
    /// The expand / collapse button over the lyrics.
    void lyricsExpandRequested(bool expanded);
    /// The heart and stars, for the current song; the owner talks to the server (as PlayerBar's).
    void starToggled(bool starred);
    void rated(int stars);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    void updatePolish() override;

private:
    void onState();
    void showPosition();
    void updateLyricsActive();
    void finishExpand();
    /// Lays out the title and controls in the column `x`..`x + width`; returns the top of the block.
    double layoutCard(double x, double width, double bottom);
    double layoutSpread(double x, double width, double bottom);
    void layoutPanel(const QRectF& panel, double narrowWidth, double windowWidth);

    services::PlayerActions& player_;
    services::PlayerState state_;
    NowPlayingLayout layout_ = NowPlayingLayout::Card;

    QQuickItem* art_;
    AmbientCover* ambient_;
    std::unique_ptr<Backdrop> backdrop_;
    /// The shell's context with this screen's art as the backdrop, for the controls on the card and panel.
    std::unique_ptr<UiContext> ui_;
    /// Darkens the left of the window behind expanded lyrics.
    RoundedRect* dim_;

    /// The left column: back button, art and controls; fades and drifts away when the lyrics expand.
    QQuickItem* column_;
    IconButton* back_;
    QQuickItem* artSlot_;
    CoverImage* cover_;

    Glass* card_;
    /// The title and controls: on the card in Card, on the art in Spread.
    QQuickItem* controls_;
    std::array<Text*, 2> title_{};
    Text* detail_;
    IconButton* heart_;
    player::RatingStars* stars_;
    Text* elapsed_;
    ThinSlider* seek_;
    Text* total_;
    IconButton* mute_;
    ThinSlider* volume_;
    IconButton* previous_;
    PlayButton* play_;
    IconButton* next_;
    PillButton* mix_;
    Text* badge_;

    Glass* panel_;
    /// The panel's contents, apart from its glass so they stay when the glass goes (Spread, expanded lyrics).
    QQuickItem* panelBox_;
    RoundedRect* tabPill_;
    Tween* tabSlide_;
    std::array<NowPlayingTab*, 2> tabs_{};
    IconButton* expand_;
    Tween* expandShown_;
    QueuePanel* queue_;
    lyrics::LyricsView* lyricsView_;
    bool lyrics_ = false;

    // Expanding: `spread_` widens the panel over the window; the case and the lyrics fade through.
    bool expanded_ = false;
    bool lyricsWide_ = false;
    Tween* spread_;
    Tween* caseAlpha_;
    Tween* lyricsAlpha_;
    QTimer wideSwap_;

    player::PlaybackClock clock_;
    player::FrameTicker* ticker_;
    std::optional<double> dragging_;
    int beforeMute_ = 100;
    std::string songId_;
    std::unordered_map<std::string, bool> starred_;
    std::unordered_map<std::string, int> ratings_;
};

}  // namespace apollo::ui
