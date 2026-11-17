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
class CoverImage;
class IconButton;
class PillButton;
class Pressable;
class ScrollView;
class SongRow;
class Text;
class Tween;
namespace player {
class RatingStars;
}

/// One album (port of Pages AlbumPage, without the jewel case for now): big cover, title, the artist as a link,
/// year, genre, song count and total time, Play / Shuffle / Instant mix, a heart and the album's stars; then the tracks, with a
/// "Disc N" heading per disc on multi-disc albums, and the file format at the end. Clicking a track plays the album
/// from it. The album's art glows behind the app while the page is open.
class AlbumPage : public Page {
    Q_OBJECT

public:
    AlbumPage(PageEnv& env, const QString& albumId, QQuickItem* parent = nullptr);

    enum class State { Loading, Ready, Failed };
    State state() const { return state_; }
    /// Loaded album; meaningful once state() is Ready.
    const AlbumWithSongs& album() const { return album_; }

    // What the buttons and rows do; public so tests can drive them.
    void play(int index);
    void playShuffled();
    void mix();
    void openArtist();

    // The page's parts, for tests and the debug driver; null until loaded.
    const std::vector<SongRow*>& rows() const { return rows_; }
    /// The row shown as playing, or -1.
    int playingIndex() const;
    /// The "Disc N" headings in order.
    const std::vector<Text*>& discHeadings() const { return discHeadings_; }
    PillButton* playButton() const { return playButton_; }
    PillButton* shuffleButton() const { return shuffleButton_; }
    PillButton* mixButton() const { return mixButton_; }
    Pressable* artistLink() const { return artistLink_; }
    Text* errorText() const { return error_; }
    IconButton* heart() const { return heart_; }
    player::RatingStars* stars() const { return stars_; }
    ScrollView* scroller() const { return scroll_; }

    bool pageKey(int key) override;
    /// Lays out at once instead of before the next frame (tests).
    void relayout();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;

private:
    void show(const AlbumWithSongs& album);
    void fail(const QString& message);
    void buildHeader();
    void buildTracks();
    void showPlaying();
    void restyleHeart();
    /// Lays out the header for a content `width`; returns its height.
    double layoutHeader(double width);

    PageEnv& env_;
    QString albumId_;
    State state_ = State::Loading;
    AlbumWithSongs album_;
    std::optional<std::string> playingId_;
    /// The rows were just rebuilt and don't show the playing song yet.
    bool rowsUnlit_ = false;

    ScrollView* scroll_;
    Tween* reveal_;
    Text* error_;

    QQuickItem* header_ = nullptr;
    CoverImage* cover_ = nullptr;
    Text* title_ = nullptr;
    Pressable* artistLink_ = nullptr;
    Text* artistText_ = nullptr;
    Text* facts_ = nullptr;
    QQuickItem* actions_ = nullptr;
    PillButton* playButton_ = nullptr;
    PillButton* shuffleButton_ = nullptr;
    PillButton* mixButton_ = nullptr;
    IconButton* heart_ = nullptr;
    player::RatingStars* stars_ = nullptr;

    /// Rows and headings in list order, as album_tracks::lines gives them.
    std::vector<QQuickItem*> lines_;
    std::vector<SongRow*> rows_;
    std::vector<Text*> discHeadings_;
    Text* footer_ = nullptr;
};

}  // namespace apollo::ui
