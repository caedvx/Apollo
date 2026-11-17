// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/home_page.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/home_chips.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Library AlbumGrid: 40 px below the last row, above the player bar.
constexpr double BOTTOM_ROOM = 40;

/// Where Home was when it was last closed (CdShelf HomeShelfState, which the the old app shell holds). Pages are
/// rebuilt on every visit, so this lives outside the page: a child object of the library, found by its name, so
/// there is one per logged-in session and it goes when the session does.
struct HomeMemory : QObject {
    HomeSort sort = HomeSort::ArtistChrono;
    bool saved = false;
    /// The album at the top-left of the view and how far its row had scrolled past the top...
    std::string topId;
    int topIndex = 0;
    double intoRow = 0;
    /// ...or, while the header was still in view, the plain offset.
    bool inHeader = true;
    double offset = 0;
};

HomeMemory& memoryFor(const PageEnv& env) {
    static const QString name = QStringLiteral("apollo-home-memory");
    // dynamic_cast rather than qobject_cast: HomeMemory has no Q_OBJECT of its own.
    if (auto* found = dynamic_cast<HomeMemory*>(env.library.findChild<QObject*>(name, Qt::FindDirectChildrenOnly))) {
        return *found;
    }
    auto* memory = new HomeMemory;
    memory->setObjectName(name);
    memory->setParent(&env.library);
    return *memory;
}

QString albumCount(size_t count) {
    return count == 1 ? QStringLiteral("1 album") : QStringLiteral("%1 albums").arg(count);
}

}  // namespace

HomePage::HomePage(PageEnv& env, QQuickItem* parent) : Page(parent), env_(env), sort_(memoryFor(env).sort) {
    grid_ = new VirtualGrid(this);
    grid_->setGutter(metrics::GUTTER);
    grid_->setTileHeight(&AlbumTile::heightFor);

    // The title and chips scroll with the albums, as the grid's header.
    top_ = new QQuickItem;
    title_ = new PageHeader(env_.ui, QStringLiteral("Home"), QString(), top_);
    chips_ = new HomeChips(env_.ui, sort_, top_);
    connect(chips_, &HomeChips::picked, this, &HomePage::setSort);
    auto fitTop = [this] {
        title_->setWidth(top_->width());
        chips_->setWidth(top_->width());
        chips_->setY(title_->implicitHeight());
        top_->setImplicitHeight(title_->implicitHeight() + chips_->implicitHeight());
    };
    connect(top_, &QQuickItem::widthChanged, top_, fitTop);
    connect(title_, &QQuickItem::implicitHeightChanged, top_, fitTop);
    connect(chips_, &QQuickItem::implicitHeightChanged, top_, fitTop);
    fitTop();
    grid_->setHeader(top_);

    // Delegates are reused for other albums as the grid scrolls, so each handler asks the tile which album it
    // shows at the moment it is clicked.
    grid_->setDelegate(
        [this](QQuickItem* parent) {
            auto* tile = new AlbumTile(env_.ui, parent);
            connect(tile, &Pressable::clicked, this, [this, tile] {
                env_.open(Dest{Dest::Kind::Album, QString::fromStdString(tile->album().id)});
            });
            connect(tile, &AlbumTile::playClicked, this, [this, tile] { ui::playAlbum(env_, tile->album().id); });
            connect(tile, &ContextPressable::contextRequested, this, [this, tile](QPointF at) {
                ContextMenu::open(env_.ui, tile, at, menus::forAlbum(env_, tile->album()));
            });
            return tile;
        },
        [this](QQuickItem* item, int index) {
            static_cast<AlbumTile*>(item)->setAlbum(albums_[static_cast<size_t>(index)]);
        });

    error_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    error_->setVisible(false);
    grid_->setOpacity(0);
    reveal_ = new Tween(0, [this](double v) { grid_->setOpacity(v); }, this);
    reveal_->to(1, motion::MOVE);

    connect(this, &Page::chromeChanged, this, &QQuickItem::polish);
    // Noted as it happens rather than when the page goes: by the time a page is destroyed it has been taken out
    // of the scene, and its grid no longer measures its header.
    connect(grid_, &ScrollView::scrolled, this, [this] {
        if (state_ == State::Ready && !restorePending_) remember();
    });
    // Aliases changed or the cache was dropped: ask again (the answer keeps the scroll position).
    connect(&env_.library, &LibraryData::changed, this, [this] {
        remember();
        restorePending_ = true;
        load();
    });

    restorePending_ = memoryFor(env_).saved;
    load();
}

void HomePage::setSort(HomeSort sort) {
    if (sort == sort_) return;
    sort_ = sort;
    chips_->setSelected(sort);
    HomeMemory& memory = memoryFor(env_);
    memory.sort = sort;
    memory.saved = false;
    restorePending_ = false;
    grid_->scrollTo(0);
    load();
}

void HomePage::load() {
    const int token = ++loadToken_;
    auto done = [this, token, sort = sort_](const std::vector<Album>& albums) {
        if (token != loadToken_) return;
        // The default order comes sorted from LibraryData; the others are put in order here.
        if (sort == HomeSort::ArtistChrono) show(albums);
        else show(home_sort::arrange(sort, albums, env_.library.aliases().names()));
    };
    auto failed = [this, token](const QString& message) {
        if (token == loadToken_) fail(message);
    };
    if (sort_ == HomeSort::ArtistChrono) env_.library.albums(this, done, failed);
    else env_.library.albumList(home_sort::apiType(sort_), this, done, failed);
}

void HomePage::show(const std::vector<Album>& albums) {
    albums_ = albums;
    state_ = State::Ready;
    error_->setVisible(false);
    title_->setSubtitle(albumCount(albums_.size()));
    grid_->setCount(static_cast<int>(albums_.size()));
    polish();
}

void HomePage::fail(const QString& message) {
    state_ = State::Failed;
    albums_.clear();
    grid_->setCount(0);
    title_->setSubtitle(QString());
    error_->setText(QStringLiteral("Couldn't load this: ") + message);
    error_->setVisible(true);
    polish();
}

void HomePage::openAlbum(int index) {
    if (index < 0 || index >= static_cast<int>(albums_.size())) return;
    env_.open(Dest{Dest::Kind::Album, QString::fromStdString(albums_[static_cast<size_t>(index)].id)});
}

void HomePage::playAlbum(int index) {
    if (index < 0 || index >= static_cast<int>(albums_.size())) return;
    ui::playAlbum(env_, albums_[static_cast<size_t>(index)].id);
}

void HomePage::remember() {
    HomeMemory& memory = memoryFor(env_);
    memory.sort = sort_;
    memory.saved = true;
    memory.offset = grid_->offset();
    const virtual_layout::Grid g = grid_->metrics();
    const double intoItems = grid_->offset() - grid_->headerHeight();
    memory.inHeader = intoItems < 0 || albums_.empty() || g.stride <= 0;
    if (memory.inHeader) return;
    const int row = static_cast<int>(intoItems / g.stride);
    memory.topIndex = std::min(row * g.columns, static_cast<int>(albums_.size()) - 1);
    memory.topId = albums_[static_cast<size_t>(memory.topIndex)].id;
    memory.intoRow = intoItems - row * g.stride;
}

// Puts the remembered album back at the top, in whatever column it now falls (the width may have changed).
void HomePage::restore() {
    const HomeMemory& memory = memoryFor(env_);
    if (memory.inHeader) {
        grid_->scrollTo(memory.offset);
        return;
    }
    const virtual_layout::Grid g = grid_->metrics();
    const int index = home_sort::resumeIndex(albums_, memory.topId, memory.topIndex);
    const int row = index / std::max(1, g.columns);
    grid_->scrollTo(grid_->headerHeight() + row * g.stride + std::clamp(memory.intoRow, 0.0, g.stride));
}

bool HomePage::pageKey(int key) { return grid_->scrollKey(key); }

void HomePage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

void HomePage::relayout() { updatePolish(); }

void HomePage::updatePolish() {
    grid_->setSize(size());
    grid_->setPadding(chromeTop(), chromeBottom() + BOTTOM_ROOM);

    // The error sits in the room under the header, between the bars.
    const double roomTop = chromeTop() + grid_->headerHeight();
    const double roomH = std::max(0.0, height() - roomTop - chromeBottom());
    error_->setWidth(std::min(error_->implicitWidth(), std::max(0.0, width() - 2 * metrics::GUTTER)));
    error_->setPosition(QPointF(std::round((width() - error_->width()) / 2),
                                std::round(roomTop + (roomH - error_->implicitHeight()) / 2)));

    if (restorePending_ && state_ == State::Ready && width() > 0 && height() > 0) {
        restorePending_ = false;
        grid_->relayout();
        restore();
    }
}

}  // namespace apollo::ui
