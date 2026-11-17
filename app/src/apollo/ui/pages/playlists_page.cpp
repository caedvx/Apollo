// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/playlists_page.hpp"

#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/dialog.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/playlist_parts.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/page_env.hpp"

namespace apollo::ui {

namespace {
// CollectionPages PlaylistsScreen: GridCells.Adaptive(196), 14 apart both ways, 16 at the sides,
// chromeTop + 4 above and 40 + chromeBottom below.
constexpr double MIN_CARD = 196;
constexpr double CARD_GAP = 14;
constexpr double SIDE = 16;
constexpr double TOP_EXTRA = 4;
constexpr double BOTTOM_EXTRA = 40;
}  // namespace

PlaylistsPage::PlaylistsPage(PageEnv& env, QQuickItem* parent) : Page(parent), env_(env) {
    grid_ = new VirtualGrid(this);
    grid_->setGutter(SIDE);
    grid_->setMinTileWidth(MIN_CARD);
    grid_->setGaps(CARD_GAP, CARD_GAP);
    grid_->setTileHeight(&PlaylistCard::heightFor);
    grid_->setVisible(false);
    grid_->setDelegate(
        [this](QQuickItem* parent) {
            auto* card = new PlaylistCard(env_.ui, parent);
            connect(card, &Pressable::clicked, this, [this, card] {
                env_.open(Dest{Dest::Kind::Playlist, QString::fromStdString(card->playlist().id)});
            });
            connect(card, &ContextPressable::contextRequested, this, [this, card](QPointF at) {
                ContextMenu::open(env_.ui, card, at, playlistMenu(env_, card->playlist()));
            });
            return card;
        },
        [this](QQuickItem* item, int index) {
            static_cast<PlaylistCard*>(item)->setPlaylist(playlists_[static_cast<size_t>(index)]);
        });

    note_ = new PageNote(this);
    header_ = new CollectionHeader(QStringLiteral("Playlists"));
    new_ = new PillButton(env_.ui, QStringLiteral("New playlist"), true, QStringLiteral("add"), header_);
    new_->setObjectName(QStringLiteral("newPlaylist"));
    header_->setTrailing({CollectionHeader::Trailing{new_}});
    connect(new_, &Pressable::clicked, this, [this] {
        PageEnv& env = env_;
        openNameDialog(env_.ui, new_, QStringLiteral("New playlist"), QStringLiteral("Create"), QString(),
                       [&env](const QString& name) { env.library.createPlaylist(name, {}); });
    });
    ownHeader_ = placeHeader(env_, this, header_);
    connect(header_, &QQuickItem::implicitHeightChanged, this, &PlaylistsPage::place);

    connect(this, &Page::chromeChanged, this, &PlaylistsPage::place);
    connect(&env_.library, &LibraryData::changed, this, &PlaylistsPage::load);
    place();
    load();
}

void PlaylistsPage::load() {
    env_.library.playlists(
        this, [this](const std::vector<Playlist>& playlists) { show(playlists); },
        [this](const QString& message) {
            if (!playlists_.empty()) return;  // keep what is shown when a reload fails
            note_->show(QStringLiteral("Couldn't load this: ") + message);
        });
}

void PlaylistsPage::show(std::vector<Playlist> playlists) {
    playlists_ = std::move(playlists);
    if (header_) header_->setDetail(playlists_.empty() ? QString() : QStringLiteral("%1 playlists").arg(playlists_.size()));
    grid_->setCount(static_cast<int>(playlists_.size()));
    grid_->setVisible(!playlists_.empty());
    if (playlists_.empty()) {
        note_->show(QStringLiteral("No playlists yet"));
    } else {
        note_->hide();
        fadeIn(grid_, reveal_);
    }
}

QString PlaylistsPage::note() const { return note_->text(); }

bool PlaylistsPage::pageKey(int key) { return grid_->isVisible() && grid_->scrollKey(key); }

void PlaylistsPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) place();
}

void PlaylistsPage::place() {
    const double top = chromeTop() + ownHeaderHeight(header_, ownHeader_);
    grid_->setPosition(QPointF(0, 0));
    grid_->setSize(size());
    grid_->setPadding(top + TOP_EXTRA, BOTTOM_EXTRA + chromeBottom());
    note_->place(top, chromeBottom());
}

}  // namespace apollo::ui
