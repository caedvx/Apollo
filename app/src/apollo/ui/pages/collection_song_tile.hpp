// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "apollo/model/models.hpp"
#include "apollo/ui/library/widgets.hpp"

namespace apollo::ui {

struct PageEnv;
struct UiContext;
class Glass;
class HoverBackground;
class Icon;
class IconButton;
class RoundedRect;
class Text;

/// A song as a tile of its own (CollectionPages SongTile): a piece of glass 76 px tall with 22 px corners holding
/// the cover, the title, "artist · album" and "N · 3:07", with a heart at the end on hover or when starred. The
/// playing song's tile is lit, its title bold and a mark stands before its time. clicked() plays it; right click asks
/// for the song menu.
class SongTile : public ContextPressable {
    Q_OBJECT

public:
    static constexpr double HEIGHT = 76;
    /// Narrowest a tile gets in a grid (CollectionPages TILE_MIN).
    static constexpr double MIN_WIDTH = 300;

    explicit SongTile(UiContext& ui, QQuickItem* parent = nullptr);

    /// `number` is the song's place in its list, counted from 1.
    void setSong(const Song& song, int number);
    const Song& song() const { return song_; }
    void setPlaying(bool playing);
    bool playing() const { return playing_; }
    void setStarred(bool starred);
    bool starred() const { return starred_; }

    IconButton* heart() const { return heart_; }
    Text* title() const { return title_; }
    Text* detail() const { return detail_; }
    Text* facts() const { return facts_; }

    /// For VirtualGrid::setTileHeight: the height doesn't depend on the width.
    static double heightFor(double width);

signals:
    /// The heart was clicked; `starred` is the new state (already shown).
    void starToggled(bool starred);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();
    void restyle();

    Song song_;
    bool playing_ = false;
    bool starred_ = false;
    Glass* glass_;
    RoundedRect* highlight_;
    HoverBackground* hover_;
    CoverImage* cover_;
    Text* title_;
    Text* detail_;
    Icon* playingMark_;
    Text* facts_;
    IconButton* heart_;
};

/// Shows the tile's heart as the library knows it (what was set this session wins) and keeps it so: a click writes
/// through the library, and a change made elsewhere comes back (context_menu.hpp's followMarks, for tiles).
void followMarks(PageEnv& env, SongTile* tile);
void showMarks(PageEnv& env, SongTile* tile);

}  // namespace apollo::ui
