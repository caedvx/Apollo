// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/pages/home_sort.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class AlbumTile;
class HomeChips;
class PageHeader;
class Text;
class Tween;
class VirtualGrid;

/// The Home page (port of CdShelf HomeScreen, drawn as a flat grid of AlbumTiles for now): "Home" with the album
/// count, the sort chips, then every album. Clicking a tile opens the album, its play button plays it, right click
/// opens the album menu. Remembers its sort and where it was scrolled to when you come back (for the life of `env`).
class HomePage : public Page {
    Q_OBJECT

public:
    explicit HomePage(PageEnv& env, QQuickItem* parent = nullptr);

    enum class State { Loading, Ready, Failed };
    State state() const { return state_; }
    const std::vector<Album>& albums() const { return albums_; }
    HomeSort sort() const { return sort_; }
    void setSort(HomeSort sort);

    // What a tile does; public so tests can drive them.
    void openAlbum(int index);
    void playAlbum(int index);

    VirtualGrid* grid() const { return grid_; }
    Text* errorText() const { return error_; }

    bool pageKey(int key) override;
    /// Lays out at once instead of before the next frame (tests).
    void relayout();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;

private:
    void load();
    void show(const std::vector<Album>& albums);
    void fail(const QString& message);
    void remember();
    void restore();

    PageEnv& env_;
    HomeSort sort_;
    State state_ = State::Loading;
    std::vector<Album> albums_;
    /// Bumped by every load, so an answer for an older sort is ignored.
    int loadToken_ = 0;
    /// A saved scroll position waiting for the grid to have a size.
    bool restorePending_ = false;

    VirtualGrid* grid_;
    QQuickItem* top_;
    PageHeader* title_;
    HomeChips* chips_;
    Text* error_;
    Tween* reveal_;
};

}  // namespace apollo::ui
