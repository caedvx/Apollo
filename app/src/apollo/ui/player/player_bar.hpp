// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

namespace apollo::services {
class PlayerActions;
}

namespace apollo::ui {

struct UiContext;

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
signals:
    void toggleQueue();
    void openNowPlaying();
    void openLyrics();
    void starToggled(bool starred);
    void rated(int stars);
};

}  // namespace apollo::ui
