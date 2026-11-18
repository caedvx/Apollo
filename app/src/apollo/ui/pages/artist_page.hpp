// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class AlbumCaseTile;
class PillButton;
class Text;
class Tween;
class VirtualGrid;

namespace cd {
class Disc;
}

/// "12 albums · 1998–2021" under the artist's name (BrowsePages ArtistPage): the count, then the span of years
/// (one year when they are all the same, nothing when none is known).
QString artistSummary(const std::vector<Album>& albums);

/// Plays every song of `albums`, album after album in the order given, each in track order: loads the albums
/// through the library (from memory when it can), then starts the queue at the first song. Albums that fail to
/// load are left out; if nothing loads, says so. Nothing happens if `context` is gone by then.
void playArtistAlbums(PageEnv& env, const std::vector<Album>& albums, QObject* context);

/// One artist (BrowsePages ArtistPage): the artist's disc, the name, the album count and years, Instant mix and
/// Play all down the left; the discography as a grid of jewel cases on the right, newest first. The page's art goes
/// behind the app while it is open.
class ArtistPage : public Page {
    Q_OBJECT

public:
    ArtistPage(PageEnv& env, const QString& artistId, QQuickItem* parent = nullptr);

    /// What is on screen (tests).
    bool loading() const { return loading_; }
    const QString& error() const { return error_; }
    const ArtistWithAlbums& artist() const { return artist_; }
    VirtualGrid* grid() const { return grid_; }
    cd::Disc* disc() const { return disc_; }
    PillButton* playAllButton() const { return playAll_; }
    PillButton* mixButton() const { return mix_; }

    void playAll();
    void mix();

    bool pageKey(int key) override;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void load();
    void show(const ArtistWithAlbums& artist);
    void fail(const QString& message);
    void place();
    void bindTile(AlbumCaseTile* tile, int index);

    PageEnv& env_;
    QString id_;
    ArtistWithAlbums artist_;
    bool loading_ = true;
    QString error_;

    QQuickItem* side_;
    cd::Disc* disc_;
    Text* name_;
    Text* summary_;
    PillButton* playAll_;
    PillButton* mix_;
    VirtualGrid* grid_;
    Text* message_;
    Tween* reveal_;
};

}  // namespace apollo::ui
