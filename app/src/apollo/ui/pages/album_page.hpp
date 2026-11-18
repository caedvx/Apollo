// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <optional>
#include <string>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class ClampedText;
class IconButton;
class PillButton;
class Pressable;
class ScrollView;
class Text;
class TrackTile;
class Tween;
namespace cd {
class Disc;
class DiscSpin;
class JewelCase;
}  // namespace cd
namespace player {
class RatingStars;
}

/// One album as an opened jewel case and its booklet spread (port of Pages AlbumPage). The left of the page holds
/// the case lying open with its disc in the tray (turning while this album plays), the title, the artist (a link)
/// with year, song count and length, and Play / Shuffle / Instant mix, a heart and the album's stars; the right is
/// the tracklist as glass tiles in as many columns as fit, a "Disc N" heading per disc on multi-disc albums and the
/// file format at the end. Playing anything lifts the disc out of the tray and opens Now Playing. The album's art
/// glows behind the app while the page is open.
///
/// With the shell's CaseFlight bringing this album's case from the Home shelf, the page reports where its case is
/// on every layout, hands the flight its case and spin, and hides its own case until the flying one has landed.
class AlbumPage : public Page {
    Q_OBJECT

public:
    AlbumPage(PageEnv& env, const QString& albumId, QQuickItem* parent = nullptr);

    enum class State { Loading, Ready, Failed };
    State state() const { return state_; }
    /// Loaded album; meaningful once state() is Ready.
    const AlbumWithSongs& album() const { return album_; }

    // What the buttons and tiles do; public so tests can drive them.
    void play(int index);
    void playShuffled();
    void mix();
    void openArtist();

    // The page's parts, for tests and the debug driver; null until loaded.
    const std::vector<TrackTile*>& tiles() const { return tiles_; }
    /// The tile shown as playing, or -1.
    int playingIndex() const;
    /// The "Disc N" headings in order.
    const std::vector<Text*>& discHeadings() const { return discHeadings_; }
    PillButton* playButton() const { return playButton_; }
    PillButton* shuffleButton() const { return shuffleButton_; }
    PillButton* mixButton() const { return mixButton_; }
    Pressable* artistLink() const { return artistLink_; }
    ClampedText* title() const { return title_; }
    Text* errorText() const { return error_; }
    IconButton* heart() const { return heart_; }
    player::RatingStars* stars() const { return stars_; }
    ScrollView* scroller() const { return scroll_; }
    cd::JewelCase* jewelCase() const { return case_; }
    cd::DiscSpin* discSpin() const { return spin_; }
    /// The copy of the disc rising out of the tray after a play; shown only while it moves.
    cd::Disc* liftingDisc() const { return liftDisc_; }

    bool pageKey(int key) override;
    /// Lays out at once instead of before the next frame (tests).
    void relayout();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;

private:
    void show(const AlbumWithSongs& album);
    void fail(const QString& message);
    void buildSpread();
    void buildTracks();
    void showPlaying();
    void restyleHeart();
    void followFlight();
    void played();
    void placeLift();
    /// Lays out the left column `width` wide from `top`.
    void layoutSpread(double left, double top, double width);
    /// Lays out the tiles in the scroller.
    void layoutTracks();

    PageEnv& env_;
    QString albumId_;
    State state_ = State::Loading;
    AlbumWithSongs album_;
    std::optional<std::string> playingId_;
    /// The tiles were just rebuilt and don't show the playing song yet.
    bool tilesUnlit_ = false;

    QQuickItem* body_;
    Tween* reveal_;
    Text* error_;
    cd::DiscSpin* spin_;
    Tween* lift_;

    cd::JewelCase* case_ = nullptr;
    cd::Disc* liftDisc_ = nullptr;
    ClampedText* title_ = nullptr;
    Pressable* artistLink_ = nullptr;
    Text* artistText_ = nullptr;
    Text* facts_ = nullptr;
    QQuickItem* actions_ = nullptr;
    PillButton* playButton_ = nullptr;
    PillButton* shuffleButton_ = nullptr;
    PillButton* mixButton_ = nullptr;
    IconButton* heart_ = nullptr;
    player::RatingStars* stars_ = nullptr;

    ScrollView* scroll_ = nullptr;
    /// Tiles and headings in list order, as album_tracks::lines gives them.
    std::vector<QQuickItem*> lines_;
    std::vector<TrackTile*> tiles_;
    std::vector<Text*> discHeadings_;
    Text* footer_ = nullptr;
};

}  // namespace apollo::ui
