// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/home_page.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/home_chips.hpp"
#include "apollo/ui/pages/home_shelf.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

/// Where Home was when it was last closed (CdShelf HomeShelfState, which the the old app shell holds). Pages are
/// rebuilt on every visit, so this lives outside the page: a child object of the library, found by its name, so
/// there is one per logged-in session and it goes when the session does.
struct HomeMemory : QObject {
    HomeSort sort = HomeSort::ArtistChrono;
    /// The album facing you, and its place should it be gone when you come back.
    std::string centreId;
    int centreIndex = 0;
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
    title_ = new PageHeader(env_.ui, QStringLiteral("Home"), QString(), this);
    chips_ = new HomeChips(env_.ui, sort_, this);
    connect(chips_, &HomeChips::picked, this, &HomePage::setSort);
    connect(title_, &QQuickItem::implicitHeightChanged, this, &QQuickItem::polish);
    connect(chips_, &QQuickItem::implicitHeightChanged, this, &QQuickItem::polish);

    shelf_ = new HomeShelf(env_, this);
    shelf_->setVisible(false);
    connect(shelf_, &HomeShelf::centreChanged, this, &HomePage::centred);

    error_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    error_->setVisible(false);
    shelf_->setOpacity(0);
    reveal_ = new Tween(0, [this](double v) { shelf_->setOpacity(v); }, this);
    reveal_->to(1, motion::MOVE);

    connect(this, &Page::chromeChanged, this, &QQuickItem::polish);
    // Aliases changed or the cache was dropped: ask again (the shelf keeps its place).
    connect(&env_.library, &LibraryData::changed, this, &HomePage::load);

    load();
}

void HomePage::setSort(HomeSort sort) {
    if (sort == sort_) return;
    sort_ = sort;
    chips_->setSelected(sort);
    HomeMemory& memory = memoryFor(env_);
    memory.sort = sort;
    memory.centreId.clear();
    memory.centreIndex = 0;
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
    const bool fresh = shown_ != sort_;
    shown_ = sort_;
    // A fresh shelf starts at the album that faced you last time (or its place); a reload keeps where it is.
    const HomeMemory& memory = memoryFor(env_);
    const int start = home_sort::resumeIndex(albums_, memory.centreId, memory.centreIndex);
    shelf_->setAlbums(albums_);
    if (fresh) shelf_->jumpTo(start);
    shelf_->setVisible(!albums_.empty());
    polish();
}

void HomePage::fail(const QString& message) {
    state_ = State::Failed;
    albums_.clear();
    shown_.reset();
    shelf_->setAlbums({});
    shelf_->setVisible(false);
    title_->setSubtitle(QString());
    error_->setText(QStringLiteral("Couldn't load this: ") + message);
    error_->setVisible(true);
    polish();
}

void HomePage::centred(int index) {
    if (index < 0 || index >= static_cast<int>(albums_.size())) return;
    const Album& album = albums_[static_cast<size_t>(index)];
    HomeMemory& memory = memoryFor(env_);
    memory.centreIndex = index;
    memory.centreId = album.id;
    // The facing album's art fills the backdrop (BackdropFrom).
    if (env_.shell) env_.shell->claimBackdrop(this, album.coverArt ? QString::fromStdString(*album.coverArt) : QString());
}

bool HomePage::pageKey(int key) { return shelf_->isVisible() && shelf_->key(key); }

void HomePage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

void HomePage::relayout() {
    updatePolish();
    shelf_->relayout();
}

void HomePage::updatePolish() {
    // Title and chips at the gutter (the old app's 28 px padding), the shelf in the rest, above the player bar.
    const double innerW = std::max(0.0, width() - 2 * metrics::GUTTER);
    title_->setWidth(innerW);
    chips_->setWidth(innerW);
    title_->setPosition(QPointF(metrics::GUTTER, chromeTop()));
    chips_->setPosition(QPointF(metrics::GUTTER, chromeTop() + title_->implicitHeight()));
    const double top = chips_->y() + chips_->implicitHeight();
    shelf_->setPosition(QPointF(0, top));
    shelf_->setSize(QSizeF(width(), std::max(0.0, height() - top - chromeBottom())));

    // The error sits in the room under the chips, between the bars.
    const double roomH = std::max(0.0, height() - top - chromeBottom());
    error_->setWidth(std::min(error_->implicitWidth(), innerW));
    error_->setPosition(QPointF(std::round((width() - error_->width()) / 2),
                                std::round(top + (roomH - error_->implicitHeight()) / 2)));
}

}  // namespace apollo::ui
