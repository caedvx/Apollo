// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <optional>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/pages/home_sort.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class HomeChips;
class HomeShelf;
class PageHeader;
class Text;
class Tween;

/// The Home page (port of CdShelf HomeScreen): "Home" with the album count and the sort chips over the CD
/// shelf, with the facing album's art behind the app. Remembers its sort and the album facing you when you come
/// back (for the life of the session's library), as the the old app shell's HomeShelfState does.
class HomePage : public Page {
    Q_OBJECT

public:
    explicit HomePage(PageEnv& env, QQuickItem* parent = nullptr);

    enum class State { Loading, Ready, Failed };
    State state() const { return state_; }
    const std::vector<Album>& albums() const { return albums_; }
    HomeSort sort() const { return sort_; }
    void setSort(HomeSort sort);

    HomeShelf* shelf() const { return shelf_; }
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
    void centred(int index);

    PageEnv& env_;
    HomeSort sort_;
    State state_ = State::Loading;
    std::vector<Album> albums_;
    /// Bumped by every load, so an answer for an older sort is ignored.
    int loadToken_ = 0;
    /// The sort the shelf shows: a new sort starts the shelf afresh, a reload of the same one keeps its place.
    std::optional<HomeSort> shown_;

    HomeShelf* shelf_;
    PageHeader* title_;
    HomeChips* chips_;
    Text* error_;
    Tween* reveal_;
};

}  // namespace apollo::ui
