// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/favourites_page.hpp"

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/artist_case_tile.hpp"
#include "apollo/ui/pages/artists_page.hpp"
#include "apollo/ui/pages/collection_song_tile.hpp"
#include "apollo/ui/pages/playlist_parts.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/page_env.hpp"

namespace apollo::ui {

namespace {

// CollectionPages FavouritesScreen. Songs and artists: 16 at the sides, chromeTop + 4 above; albums: 28 at the
// sides, chromeTop + 8 above; all end 40 + chromeBottom from the bottom. Song tiles at least 300 wide and 10 apart
// both ways; album and artist tiles at least 176 wide, albums 20 apart across and 24 down, artists 12 both ways. The
// tabs keep 12 from the buttons after them, which sit 10 apart.
constexpr double SIDE = 16;
constexpr double SONG_GAP = 10;
constexpr double ALBUM_SIDE = 28;
constexpr double TOP_EXTRA = 4;
constexpr double ALBUM_TOP_EXTRA = 8;
constexpr double BOTTOM_EXTRA = 40;
constexpr double MIN_TILE = 176;
constexpr double ALBUM_GAP_X = 20;
constexpr double ALBUM_GAP_Y = 24;
constexpr double ARTIST_GAP = 12;
constexpr double TABS_END = 12;
constexpr double BUTTON_SPACING = 10;

QString qs(const std::string& s) { return QString::fromStdString(s); }

}  // namespace

FavouritesPage::FavouritesPage(PageEnv& env, QQuickItem* parent) : Page(parent), env_(env) {
    content_ = new QQuickItem(this);
    content_->setVisible(false);

    songs_ = new VirtualGrid(content_);
    songs_->setGutter(SIDE);
    songs_->setMinTileWidth(SongTile::MIN_WIDTH);
    songs_->setGaps(SONG_GAP, SONG_GAP);
    songs_->setTileHeight(&SongTile::heightFor);
    songs_->setDelegate(
        [this](QQuickItem* parent) {
            auto* tile = new SongTile(env_.ui, parent);
            connect(tile, &Pressable::clicked, this, [this, tile] {
                if (starred_) playSongs(env_, starred_->songs, tile->property("index").toInt());
            });
            connect(tile, &ContextPressable::contextRequested, this, [this, tile](QPointF at) {
                ContextMenu::open(env_.ui, tile, at, menus::forSong(env_, tile->song(), tile));
            });
            followMarks(env_, tile);
            return tile;
        },
        [this](QQuickItem* item, int index) {
            auto* tile = static_cast<SongTile*>(item);
            const Song& song = starred_->songs[static_cast<size_t>(index)];
            tile->setProperty("index", index);
            tile->setSong(song, index + 1);
            showMarks(env_, tile);
            tile->setPlaying(!playing_.empty() && song.id == playing_);
        });

    albums_ = new VirtualGrid(content_);
    albums_->setGutter(ALBUM_SIDE);
    albums_->setMinTileWidth(MIN_TILE);
    albums_->setGaps(ALBUM_GAP_X, ALBUM_GAP_Y);
    albums_->setTileHeight(&AlbumCaseTile::heightFor);
    albums_->setDelegate(
        [this](QQuickItem* parent) {
            auto* tile = new AlbumCaseTile(env_.ui, parent);
            connect(tile, &Pressable::clicked, this, [this, tile] {
                env_.open(Dest{Dest::Kind::Album, qs(tile->album().id)});
            });
            connect(tile, &AlbumCaseTile::playClicked, this, [this, tile] { playAlbum(env_, tile->album().id); });
            connect(tile, &ContextPressable::contextRequested, this, [this, tile](QPointF at) {
                ContextMenu::open(env_.ui, tile, at, menus::forAlbum(env_, tile->album(), tile));
            });
            return tile;
        },
        [this](QQuickItem* item, int index) {
            static_cast<AlbumCaseTile*>(item)->setAlbum(starred_->albums[static_cast<size_t>(index)]);
        });

    artists_ = new VirtualGrid(content_);
    artists_->setGutter(SIDE);
    artists_->setMinTileWidth(MIN_TILE);
    artists_->setGaps(ARTIST_GAP, ARTIST_GAP);
    artists_->setTileHeight(&ArtistCard::heightFor);
    artists_->setDelegate(
        [this](QQuickItem* parent) {
            auto* card = new ArtistCard(env_.ui, parent);
            connect(card, &Pressable::clicked, this, [this, card] {
                env_.open(Dest{Dest::Kind::Artist, qs(card->artist().id)});
            });
            connect(card, &ContextPressable::contextRequested, this, [this, card](QPointF at) {
                ContextMenu::open(env_.ui, card, at, menus::forArtist(env_, card->artist()));
            });
            return card;
        },
        [this](QQuickItem* item, int index) {
            static_cast<ArtistCard*>(item)->setArtist(starred_->artists[static_cast<size_t>(index)]);
        });

    note_ = new PageNote(this);

    header_ = new CollectionHeader(QStringLiteral("Favourites"));
    tabs_ = new Segmented(env_.ui, {QStringLiteral("Songs"), QStringLiteral("Albums"), QStringLiteral("Artists")}, header_);
    tabs_->setSelected(0);
    connect(tabs_, &Segmented::selected, this, [this](int index) { setTab(static_cast<Tab>(index)); });
    playAll_ = new PillButton(env_.ui, QStringLiteral("Play all"), true, QStringLiteral("play_arrow"), header_);
    shuffle_ = new PillButton(env_.ui, QStringLiteral("Shuffle"), false, QStringLiteral("shuffle"), header_);
    connect(playAll_, &Pressable::clicked, this, [this] {
        if (starred_) playSongs(env_, starred_->songs, 0);
    });
    connect(shuffle_, &Pressable::clicked, this, [this] {
        if (starred_) playSongs(env_, starred_->songs, 0, true);
    });
    ownHeader_ = placeHeader(env_, this, header_);
    connect(header_, &QQuickItem::implicitHeightChanged, this, &FavouritesPage::place);
    refreshHeader();

    playing_ = playingSongId(env_);
    connect(this, &Page::chromeChanged, this, &FavouritesPage::place);
    connect(&env_.library, &LibraryData::changed, this, &FavouritesPage::load);
    connect(&env_.player, &services::PlayerActions::stateChanged, this, &FavouritesPage::playingChanged);
    setTab(Tab::Songs);
    load();
}

void FavouritesPage::load() {
    env_.library.starred(
        this, [this](const Starred& starred) { show(starred); },
        [this](const QString& message) {
            if (!starred_) note_->show(QStringLiteral("Couldn't load this: ") + message);
        });
}

void FavouritesPage::show(const Starred& starred) {
    starred_ = starred;
    songs_->setCount(static_cast<int>(starred.songs.size()));
    albums_->setCount(static_cast<int>(starred.albums.size()));
    artists_->setCount(static_cast<int>(starred.artists.size()));
    content_->setVisible(true);
    fadeIn(content_, reveal_);
    setTab(tab_);
}

void FavouritesPage::setTab(Tab tab) {
    tab_ = tab;
    tabs_->setSelected(static_cast<int>(tab));
    songs_->setVisible(tab == Tab::Songs);
    albums_->setVisible(tab == Tab::Albums);
    artists_->setVisible(tab == Tab::Artists);
    if (starred_) {
        const bool empty = tab == Tab::Songs    ? starred_->songs.empty()
                           : tab == Tab::Albums ? starred_->albums.empty()
                                                : starred_->artists.empty();
        const QString what = tab == Tab::Songs ? QStringLiteral("songs") : tab == Tab::Albums ? QStringLiteral("albums") : QStringLiteral("artists");
        if (empty) note_->show(QStringLiteral("No favourite %1 yet").arg(what));
        else note_->hide();
    }
    refreshHeader();
    place();
}

void FavouritesPage::refreshHeader() {
    if (!header_) return;
    if (starred_) {
        header_->setDetail(QStringLiteral("%1 songs · %2 albums · %3 artists")
                               .arg(starred_->songs.size())
                               .arg(starred_->albums.size())
                               .arg(starred_->artists.size()));
    }
    const bool buttons = starred_ && tab_ == Tab::Songs && !starred_->songs.empty();
    if (buttons) {
        header_->setTrailing({{tabs_, TABS_END}, {playAll_, BUTTON_SPACING}, {shuffle_, 0}});
    } else {
        header_->setTrailing({{tabs_, TABS_END}});
    }
}

void FavouritesPage::playingChanged() {
    std::string now = playingSongId(env_);
    if (now == playing_) return;
    playing_ = std::move(now);
    songs_->refresh();
}

VirtualView* FavouritesPage::current() const {
    switch (tab_) {
        case Tab::Songs: return songs_;
        case Tab::Albums: return albums_;
        case Tab::Artists: return artists_;
    }
    return songs_;
}

QString FavouritesPage::note() const { return note_->text(); }

bool FavouritesPage::pageKey(int key) { return content_->isVisible() && current()->scrollKey(key); }

void FavouritesPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) place();
}

void FavouritesPage::place() {
    const double top = chromeTop() + ownHeaderHeight(header_, ownHeader_);
    const double bottom = BOTTOM_EXTRA + chromeBottom();
    content_->setSize(size());
    for (VirtualView* view : {static_cast<VirtualView*>(songs_), static_cast<VirtualView*>(albums_),
                              static_cast<VirtualView*>(artists_)}) {
        view->setPosition(QPointF(0, 0));
        view->setSize(size());
    }
    songs_->setPadding(top + TOP_EXTRA, bottom);
    albums_->setPadding(top + ALBUM_TOP_EXTRA, bottom);
    artists_->setPadding(top + TOP_EXTRA, bottom);
    note_->place(top, chromeBottom());
}

}  // namespace apollo::ui
