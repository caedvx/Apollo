// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/artist_page.hpp"

#include <QFontMetricsF>
#include <QPointer>
#include <algorithm>
#include <cmath>
#include <memory>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/artist_case_tile.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/shared_elements.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// BrowsePages ArtistPage. The left column takes 36% of the width, 28 px in from the left and 12 px short of the
// grid; the disc is 86% of the column, the name 40 px on a 44 px line 24 px below it, then the summary 4 px
// below and the buttons 16 px under that. Everything starts 24 px below the chrome.
constexpr double SIDE_SHARE = 0.36;
constexpr double SIDE_START = 28;
constexpr double SIDE_END = 12;
constexpr double PICTURE_SHARE = 0.86;
constexpr double NAME_SIZE = 40;
constexpr double NAME_LINE = 44;
constexpr double NAME_TOP = 24;
constexpr double SUMMARY_TOP = 4;
constexpr double BUTTONS_TOP = 16;
constexpr double BUTTON_GAP = 10;  // Play all is ours (the old app has only Instant mix)
constexpr double TOP_GAP = 24;
constexpr double BOTTOM_GAP = 40;
/// The disc shrinks to keep the buttons above the player bar, but not below this.
constexpr double MIN_PICTURE = 120;

// The grid: GridCells.Adaptive(172 dp), 20 dp across, 24 dp down, 8 dp after the column and 28 dp at the right.
constexpr double MIN_TILE = 172;
constexpr double COLUMN_GAP = 20;
constexpr double ROW_GAP = 24;
constexpr double GRID_START = 8;
constexpr double GRID_END = 28;

QFont nameFont() {
    QFont font = type::display();
    font.setPointSizeF(NAME_SIZE * 0.75);  // px to pt, as theme.cpp
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * NAME_SIZE);
    return font;
}

QString qs(const std::optional<std::string>& s) { return s ? QString::fromStdString(*s) : QString(); }

}  // namespace

QString artistSummary(const std::vector<Album>& albums) {
    QStringList parts{albums.size() == 1 ? QStringLiteral("1 album") : QStringLiteral("%1 albums").arg(albums.size())};
    int first = 0;
    int last = 0;
    for (const Album& album : albums) {
        if (!album.year) continue;
        first = first == 0 ? *album.year : std::min(first, *album.year);
        last = std::max(last, *album.year);
    }
    if (first > 0) {
        parts << (first == last ? QString::number(first) : QStringLiteral("%1–%2").arg(first).arg(last));
    }
    return parts.join(QStringLiteral(" · "));
}

void playArtistAlbums(PageEnv& env, const std::vector<Album>& albums, QObject* context) {
    if (albums.empty()) return;
    // Albums may answer in any order (some from memory at once, some from the server later), so each lands in its
    // own slot and the queue is built once the last one is in.
    struct Gathering {
        std::vector<std::vector<Song>> songs;
        size_t waiting = 0;
        QString error;
    };
    auto gathering = std::make_shared<Gathering>();
    gathering->songs.resize(albums.size());
    gathering->waiting = albums.size();

    auto finishOne = [&env, gathering] {
        if (--gathering->waiting > 0) return;
        std::vector<Song> queue;
        for (const std::vector<Song>& album : gathering->songs) queue.insert(queue.end(), album.begin(), album.end());
        if (queue.empty()) {
            env.notice(gathering->error.isEmpty() ? QStringLiteral("Nothing to play")
                                                  : QStringLiteral("Couldn't load the albums: ") + gathering->error);
            return;
        }
        env.player.playQueue(queue, 0);
    };

    for (size_t i = 0; i < albums.size(); ++i) {
        env.library.album(
            QString::fromStdString(albums[i].id), context,
            [gathering, finishOne, i](const AlbumWithSongs& album) {
                gathering->songs[i] = album.songs;
                finishOne();
            },
            [gathering, finishOne](const QString& message) {
                gathering->error = message;
                finishOne();
            });
    }
}

ArtistPage::ArtistPage(PageEnv& env, const QString& artistId, QQuickItem* parent)
    : Page(parent), env_(env), id_(artistId) {
    grid_ = new VirtualGrid(this);
    grid_->setMinTileWidth(MIN_TILE);
    grid_->setGaps(COLUMN_GAP, ROW_GAP);
    grid_->setGutter(GRID_END);
    grid_->setTileHeight(&AlbumCaseTile::heightFor);
    grid_->setDelegate(
        [this](QQuickItem* parent) {
            auto* tile = new AlbumCaseTile(env_.ui, parent);
            // Tiles are rebound as the grid scrolls: read the album when clicked, not now.
            connect(tile, &Pressable::clicked, this, [this, tile] {
                env_.open(Dest{Dest::Kind::Album, QString::fromStdString(tile->album().id)});
            });
            connect(tile, &AlbumCaseTile::playClicked, this, [this, tile] { playAlbum(env_, tile->album().id); });
            connect(tile, &ContextPressable::contextRequested, this, [this, tile](QPointF at) {
                ContextMenu::open(env_.ui, tile, at, menus::forAlbum(env_, tile->album(), tile));
            });
            return tile;
        },
        [this](QQuickItem* item, int index) { bindTile(static_cast<AlbumCaseTile*>(item), index); });

    // The column sits above the grid's left edge; it takes no wheel, so scrolling over it still moves the grid.
    side_ = new QQuickItem(this);
    side_->setZ(1);
    disc_ = new cd::Disc(env_.ui, side_);
    disc_->setSpins(false);
    name_ = new Text(QString(), nameFont(), colors::OnBg, side_);
    summary_ = new Text(QString(), type::body(), colors::OnTintMuted, side_);
    // the old app's one button, Instant mix, keeps its place and its white; Play all follows it in outline.
    mix_ = new PillButton(env_.ui, QStringLiteral("Instant mix"), true, QStringLiteral("shuffle"), side_);
    playAll_ = new PillButton(env_.ui, QStringLiteral("Play all"), false, QStringLiteral("play_arrow"), side_);
    connect(playAll_, &Pressable::clicked, this, &ArtistPage::playAll);
    connect(mix_, &Pressable::clicked, this, &ArtistPage::mix);

    message_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    message_->setVisible(false);

    // Nothing shows while loading; the first answer fades in (Pages Loaded.show).
    side_->setOpacity(0);
    grid_->setOpacity(0);
    reveal_ = new Tween(0, [this](double v) {
        side_->setOpacity(v);
        grid_->setOpacity(v);
    }, this);

    connect(this, &Page::chromeChanged, this, &ArtistPage::place);
    connect(&env_.library, &LibraryData::changed, this, &ArtistPage::load);
    place();
    load();
}

void ArtistPage::load() {
    env_.library.artist(
        id_, this, [this](const ArtistWithAlbums& artist) { show(artist); },
        [this](const QString& message) { fail(message); });
}

void ArtistPage::show(const ArtistWithAlbums& artist) {
    const bool first = loading_;
    loading_ = false;
    error_.clear();
    message_->setVisible(false);
    artist_ = artist;

    disc_->setCover(qs(artist.artist.coverArt));
    disc_->setPrint(QString::fromStdString(artist.artist.name));
    // The disc the artist's card was showing flies in to become this one (BrowsePages shared "disc-<id>").
    shared::tag(disc_, QStringLiteral("disc-%1").arg(QString::fromStdString(artist.artist.id)));
    name_->setText(QString::fromStdString(artist.artist.name));
    summary_->setText(artistSummary(artist.albums));
    playAll_->setVisible(!artist.albums.empty());
    grid_->setCount(static_cast<int>(artist.albums.size()));
    place();

    // The newest album's art (or the artist's picture) glows behind the app (BrowsePages BackdropFrom).
    if (env_.shell) {
        QString backdrop = artist.albums.empty() ? QString() : qs(artist.albums.front().coverArt);
        if (backdrop.isEmpty()) backdrop = qs(artist.artist.coverArt);
        if (!backdrop.isEmpty()) env_.shell->claimBackdrop(this, backdrop);
    }

    if (first) reveal_->to(1, motion::MOVE);
    else reveal_->jump(1);
}

void ArtistPage::fail(const QString& message) {
    loading_ = false;
    error_ = message;
    if (!artist_.artist.id.empty()) return;  // a reload failed: keep what is shown
    message_->setText(QStringLiteral("Couldn't load this: ") + message);
    message_->setVisible(true);
    place();
}

void ArtistPage::bindTile(AlbumCaseTile* tile, int index) { tile->setAlbum(artist_.albums[static_cast<size_t>(index)]); }

void ArtistPage::playAll() { playArtistAlbums(env_, artist_.albums, this); }

void ArtistPage::mix() {
    if (artist_.artist.id.empty()) return;
    env_.player.mixFrom(artist_.artist.id, SeedType::Artist, artist_.artist.name);
}

bool ArtistPage::pageKey(int key) { return grid_->scrollKey(key); }

void ArtistPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) place();
}

void ArtistPage::place() {
    const double w = width();
    const double h = height();
    const double sideW = std::round(w * SIDE_SHARE);
    const double top = chromeTop() + TOP_GAP;

    // The grid starts under the column's end padding so its own gutter can be the same at both sides; the
    // column covers that strip.
    const double gridX = sideW + GRID_START - GRID_END;
    grid_->setPosition(QPointF(gridX, 0));
    grid_->setSize(QSizeF(std::max(0.0, w - gridX), h));
    grid_->setPadding(top, BOTTOM_GAP + chromeBottom());

    const double inner = std::max(0.0, sideW - SIDE_START - SIDE_END);
    const double buttonsH = std::max(playAll_->implicitHeight(), mix_->implicitHeight());
    const double below = NAME_TOP + NAME_LINE + SUMMARY_TOP + summary_->implicitHeight() + BUTTONS_TOP + buttonsH;
    const double room = h - top - chromeBottom() - BOTTOM_GAP - below;
    const double side = std::floor(std::max(std::min(inner * PICTURE_SHARE, room), std::min(MIN_PICTURE, inner)));

    side_->setPosition(QPointF(SIDE_START, top));
    side_->setSize(QSizeF(inner, below + side));
    disc_->setSize(QSizeF(side, side));
    double y = side + NAME_TOP;
    // The 40 px name sits on its 44 px line, as the old UI toolkit's lineHeight centres it.
    name_->setPosition(QPointF(0, y + std::round((NAME_LINE - name_->implicitHeight()) / 2)));
    name_->setWidth(inner);
    y += NAME_LINE + SUMMARY_TOP;
    summary_->setPosition(QPointF(0, y));
    summary_->setWidth(inner);
    y += summary_->implicitHeight() + BUTTONS_TOP;
    double x = 0;
    for (PillButton* button : {mix_, playAll_}) {
        if (!button->isVisible()) continue;
        button->setPosition(QPointF(x, y + buttonsH - button->implicitHeight()));
        x += button->implicitWidth() + BUTTON_GAP;
    }

    message_->setWidth(std::min(message_->implicitWidth(), std::max(0.0, w - metrics::GUTTER * 2)));
    const double middle = h - chromeTop() - chromeBottom();
    message_->setPosition(QPointF(std::round((w - message_->width()) / 2),
                                  std::round(chromeTop() + (middle - message_->implicitHeight()) / 2)));
}

}  // namespace apollo::ui
