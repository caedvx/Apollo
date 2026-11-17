// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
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

/// The Now Playing screen, Card layout (port of player/Player NowPlaying): the playing cover glowing behind
/// everything, a back button, the big cover, and one glass card with the title, artist · album, heart and stars,
/// seek bar, volume, transport, Mix this and the audio-path badge. On the right a glass panel shows Up next or the
/// lyrics. Its glass bends its own art, not the dimmer library backdrop. Follows PlayerActions::stateChanged.
///
/// The Spread layout, the 3D case and disc and real lyrics are not ported yet: the cover stands in for the case and a
/// note for the lyrics.
class NowPlaying : public QQuickItem {
    Q_OBJECT

public:
    NowPlaying(UiContext& ui, services::PlayerActions& player, QQuickItem* parent = nullptr);
    ~NowPlaying() override;

    /// Which tab the side panel shows.
    void setLyrics(bool show);
    bool showingLyrics() const { return lyrics_; }
    QueuePanel* queue() const { return queue_; }

signals:
    /// The back button: return to the library.
    void closeRequested();
    /// A side-panel tab was picked: true for Lyrics, false for Up next.
    void lyricsRequested(bool show);
    /// The heart and stars, for the current song; the owner talks to the server (as PlayerBar's).
    void starToggled(bool starred);
    void rated(int stars);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;

private:
    void onState();
    void showPosition();
    void layoutCard(const QRectF& card);
    void layoutPanel(const QRectF& panel);

    services::PlayerActions& player_;
    services::PlayerState state_;

    QQuickItem* art_;
    AmbientCover* ambient_;
    std::unique_ptr<Backdrop> backdrop_;
    /// The shell's context with this screen's art as the backdrop, for the controls on the card and panel.
    std::unique_ptr<UiContext> ui_;

    IconButton* back_;
    CoverImage* cover_;

    Glass* card_;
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
    RoundedRect* tabPill_;
    Tween* tabSlide_;
    std::array<NowPlayingTab*, 2> tabs_{};
    QueuePanel* queue_;
    Text* lyricsNote_;
    bool lyrics_ = false;

    player::PlaybackClock clock_;
    player::FrameTicker* ticker_;
    std::optional<double> dragging_;
    int beforeMute_ = 100;
    std::string songId_;
    std::unordered_map<std::string, bool> starred_;
    std::unordered_map<std::string, int> ratings_;
};

}  // namespace apollo::ui
