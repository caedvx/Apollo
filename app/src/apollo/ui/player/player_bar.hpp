// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <optional>
#include <string>
#include <unordered_map>

#include "apollo/services/api/player_state.hpp"
#include "apollo/ui/player/playback_clock.hpp"

namespace apollo::services {
class PlayerActions;
}

namespace apollo::ui {

struct UiContext;
class IconButton;
class LibraryData;
class PlayButton;
class RoundedRect;
class Text;
class ThinSlider;

namespace player {
class BarArt;
class HoverArea;
class MixOrb;
class RatingStars;
}  // namespace player

/// The contents of the floating player bar (the shell draws the glass around it): art + title/artist, transport
/// with the glass play orb, seek bar with times, Mix this, heart and stars, audio-path badge (hidden when compact),
/// queue toggle and volume. Follows PlayerActions::stateChanged. Port of player/Player PlayerBar and its parts
/// (Transport, SeekBar, VolumeControl, MixThisButton, AudioPathBadge). Ratings/stars go through the parent's
/// signals, not the API.
class PlayerBar : public QQuickItem {
    Q_OBJECT
public:
    PlayerBar(UiContext& ui, services::PlayerActions& player, QQuickItem* parent = nullptr);
    void setCompact(bool compact);
    void setQueueOpen(bool open);
    void setArtVisible(bool visible);
    /// Heart and stars then show what the library knows (what any row set this session too) and follow its
    /// changes. Clicks still go out through starToggled() and rated(). `library` must outlive the bar, or be unset.
    void setLibrary(LibraryData* library);
signals:
    void toggleQueue();
    void openNowPlaying();
    void openLyrics();
    void starToggled(bool starred);
    void rated(int stars);

private:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;
    void onState();
    void showPosition();
    void showCover();
    void showMarks();
    void layoutLeft(double x, double width, double centreY);
    void layoutMiddle(double x, double width, double height);
    void layoutRight(double x, double width, double centreY);

    UiContext& ui_;
    services::PlayerActions& player_;
    LibraryData* library_ = nullptr;
    services::PlayerState state_;
    bool compact_ = false;
    bool queueOpen_ = false;
    bool artVisible_ = true;

    player::HoverArea* nowPlaying_;
    RoundedRect* emptyArt_;
    player::BarArt* art_;
    Text* title_;
    Text* artist_;
    IconButton* heart_;
    player::RatingStars* stars_;

    IconButton* previous_;
    PlayButton* play_;
    IconButton* next_;
    Text* elapsed_;
    ThinSlider* seek_;
    Text* total_;

    Text* badge_;
    Text* error_[2];
    IconButton* mute_;
    ThinSlider* volume_;
    IconButton* lyrics_;
    IconButton* queue_;
    player::MixOrb* mix_;

    player::PlaybackClock clock_;
    player::FrameTicker* ticker_;
    /// Where the seek thumb is while it's dragged, before the seek is sent.
    std::optional<double> dragging_;
    int beforeMute_ = 100;
    std::string songId_;
    std::optional<std::string> coverArt_;
    /// Heart and stars clicked here, shown at once while the parent saves them.
    std::unordered_map<std::string, bool> starred_;
    std::unordered_map<std::string, int> ratings_;
};

}  // namespace apollo::ui
