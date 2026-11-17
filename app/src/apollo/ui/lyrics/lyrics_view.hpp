// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QTimer>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "apollo/lyrics/lyrics.hpp"
#include "apollo/services/api/player_state.hpp"
#include "apollo/ui/lyrics/lyrics_timing.hpp"
#include "apollo/ui/player/playback_clock.hpp"

namespace apollo::services {
class PlayerActions;
}

namespace apollo::ui {
class GlassPrefs;
class Text;
}  // namespace apollo::ui

namespace apollo::ui::lyrics {

class LyricRow;
class LyricsFeed;
class LyricsLoader;
class LyricsScroll;

/// The Focus lyrics (port of LyricsView): the current song's lyrics as a scrolling list whose sung line is big,
/// bold and bright and sits a third of the way down, its words filling in as they are sung; the lines around it are
/// smaller, see-through and blurred the further away they are. A click on a line seeks there. Scrolling by hand stops
/// the following for four seconds. Unsynced lyrics are a plain list; with none, a note says so.
///
/// Loads only while active (the lyrics tab is open), through the feed's workers. Follows PlayerActions::stateChanged
/// and runs its own PlaybackClock, so the sweep moves every frame between the player's updates.
class LyricsView : public QQuickItem {
    Q_OBJECT

public:
    LyricsView(GlassPrefs& glass, services::PlayerActions& player, QQuickItem* parent = nullptr);
    ~LyricsView() override;

    /// Where lyrics come from; none means every song has none.
    void setFeed(LyricsFeed* feed);
    void setActive(bool active);
    /// Expanded lyrics are 1.2× bigger, centred and at most 760 px wide; the focus is put back in place at once.
    void setLook(double scale, bool centred, double maxLineWidth = std::numeric_limits<double>::infinity());

    /// Shows `lyrics` for the current song as if the loader had found them (the loader calls this; so do tests).
    void showLyrics(std::optional<Lyrics> lyrics);
    /// One frame `dtMs` after the last: moves the clock, the focus, the sweep and the glide.
    void tick(std::int64_t dtMs);

    // What is on screen, for tests and the demo.
    const std::optional<Lyrics>& lyrics() const { return lyrics_; }
    const std::vector<Row>& rows() const { return rows_; }
    const std::vector<LyricRow*>& rowItems() const { return items_; }
    int focus() const { return focus_; }
    bool following() const { return following_; }
    double scale() const { return scale_; }
    bool centred() const { return centred_; }
    /// The note shown instead of lyrics; empty while there are lyrics or they are loading.
    QString message() const;
    double scrollOffset() const;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;

private:
    void onState();
    void onLoaded();
    void setNote(const QString& note);
    void load();
    void rebuild();
    void layoutRows();
    void applyFocus(int focus, bool animate);
    void updateSweep();
    void startGlide();
    void glide(std::int64_t dtMs);
    void userScrolled();
    void applyMasks();
    void runTicker();
    double rowTop(int row) const;

    GlassPrefs& glass_;
    services::PlayerActions& player_;
    services::PlayerState state_;
    LyricsLoader* loader_;
    LyricsScroll* scroll_;
    Text* message_;

    bool active_ = false;
    std::string songId_;
    std::optional<Lyrics> lyrics_;
    std::vector<Row> rows_;
    std::vector<LyricRow*> items_;
    int focus_ = -1;

    double scale_ = 1;
    bool centred_ = false;
    double maxLineWidth_ = std::numeric_limits<double>::infinity();
    /// The scale the focus was last put in place at; a new one jumps instead of gliding (the old app's placedAt).
    std::optional<double> placedAt_;

    bool following_ = true;
    QTimer followResume_;
    bool gliding_ = false;
    std::int64_t glideElapsed_ = 0;
    std::int64_t pulseMs_ = 0;

    player::PlaybackClock clock_;
    player::FrameTicker* ticker_;
};

}  // namespace apollo::ui::lyrics
