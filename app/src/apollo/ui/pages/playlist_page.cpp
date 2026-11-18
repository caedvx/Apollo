// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/playlist_page.hpp"

#include <QPointer>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/cd/case_geometry.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/dialog.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/album_parts.hpp"
#include "apollo/ui/pages/collection_song_tile.hpp"
#include "apollo/ui/pages/playlist_parts.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// CollectionPages PlaylistPage: the left column takes 0.36 of the width with 28 before and 12 after it and starts
// chromeTop + 8 down; the case fills the column's width at CASE_W : CASE_H; the name is display 34 sp on 38 sp lines,
// three at most, 22 below the case; the facts 6 below that, 16 above the buttons, which sit 10 apart. The song tiles
// (at least 300 wide, 10 apart both ways) start 4 past the column and stop 16 before the edge, 40 + chromeBottom
// from the end.
constexpr double SIDE_SHARE = 0.36;
constexpr double SIDE_START = 28;
constexpr double SIDE_END = 12;
constexpr double TOP_EXTRA = 8;
constexpr double NAME_SIZE = 34;
constexpr double NAME_LINE = 38;
constexpr int NAME_LINES = 3;
constexpr double NAME_GAP = 22;
constexpr double FACTS_GAP = 6;
constexpr double BUTTONS_GAP = 16;
constexpr double BUTTON_SPACING = 10;
constexpr double LIST_START = 4;
constexpr double LIST_END = 16;
constexpr double TILE_GAP = 10;
constexpr double BOTTOM_EXTRA = 40;

QFont nameFont() {
    QFont font = type::display();
    font.setPointSizeF(NAME_SIZE * 0.75);  // px to pt, as theme.cpp
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * NAME_SIZE);
    return font;
}

QFont factsFont() { return type::body(); }

}  // namespace

PlaylistPage::PlaylistPage(PageEnv& env, const QString& id, QQuickItem* parent) : Page(parent), env_(env), id_(id) {
    content_ = new QQuickItem(this);
    content_->setVisible(false);
    side_ = new QQuickItem(content_);
    case_ = new cd::JewelCase(env_.ui, side_);
    case_->setSpine(cd::JewelCase::Spine::Hidden);
    name_ = new ClampedText(nameFont(), colors::OnBg, NAME_LINES, NAME_LINE, side_);
    facts_ = new Text(QString(), factsFont(), colors::OnTintMuted, side_);
    play_ = new PillButton(env_.ui, QStringLiteral("Play"), true, QStringLiteral("play_arrow"), side_);
    shuffle_ = new PillButton(env_.ui, QStringLiteral("Shuffle"), false, QStringLiteral("shuffle"), side_);
    connect(play_, &Pressable::clicked, this, [this] {
        if (playlist_) playSongs(env_, playlist_->songs, 0);
    });
    connect(shuffle_, &Pressable::clicked, this, [this] {
        if (playlist_) playSongs(env_, playlist_->songs, 0, true);
    });
    rename_ = new PillButton(env_.ui, QStringLiteral("Rename"), false, QString(), side_);
    delete_ = new PillButton(env_.ui, QStringLiteral("Delete"), false, QString(), side_);
    connect(rename_, &Pressable::clicked, this, [this] {
        if (!playlist_) return;
        QPointer<PlaylistPage> self(this);
        openNameDialog(env_.ui, rename_, QStringLiteral("Rename playlist"), QStringLiteral("Rename"),
                       QString::fromStdString(playlist_->playlist.name), [self](const QString& name) {
                           if (self) self->rename(name);
                       });
    });
    connect(delete_, &Pressable::clicked, this, &PlaylistPage::confirmDelete);

    list_ = new VirtualGrid(content_);
    list_->setGutter(LIST_END);
    list_->setMinTileWidth(SongTile::MIN_WIDTH);
    list_->setGaps(TILE_GAP, TILE_GAP);
    list_->setTileHeight(&SongTile::heightFor);
    list_->setDelegate(
        [this](QQuickItem* parent) {
            auto* tile = new SongTile(env_.ui, parent);
            // The tile remembers its place in the playlist (the same song can be in it twice).
            connect(tile, &Pressable::clicked, this, [this, tile] {
                if (playlist_) playSongs(env_, playlist_->songs, tile->property("index").toInt());
            });
            connect(tile, &ContextPressable::contextRequested, this, [this, tile](QPointF at) {
                // The song's own menu, then the playlist's edits for this place in it.
                std::vector<MenuEntry> entries = menus::forSong(env_, tile->song(), tile);
                const int index = tile->property("index").toInt();
                entries.push_back({QStringLiteral("arrow_upward"), QStringLiteral("Move up"),
                                   [this, index] { move(index, index - 1); }});
                entries.push_back({QStringLiteral("arrow_downward"), QStringLiteral("Move down"),
                                   [this, index] { move(index, index + 1); }});
                entries.push_back({QStringLiteral("close"), QStringLiteral("Remove from playlist"),
                                   [this, index] { remove(index); }});
                ContextMenu::open(env_.ui, tile, at, std::move(entries));
            });
            followMarks(env_, tile);
            return tile;
        },
        [this](QQuickItem* item, int index) {
            auto* tile = static_cast<SongTile*>(item);
            const Song& song = playlist_->songs[static_cast<size_t>(index)];
            tile->setProperty("index", index);
            tile->setSong(song, index + 1);
            showMarks(env_, tile);
            tile->setPlaying(!playing_.empty() && song.id == playing_);
        });

    note_ = new PageNote(this);
    playing_ = playingSongId(env_);

    connect(this, &Page::chromeChanged, this, &PlaylistPage::place);
    connect(&env_.library, &LibraryData::changed, this, &PlaylistPage::load);
    connect(&env_.player, &services::PlayerActions::stateChanged, this, &PlaylistPage::playingChanged);
    place();
    load();
}

void PlaylistPage::load() {
    env_.library.playlist(
        id_, this, [this](const PlaylistWithSongs& playlist) { show(playlist); },
        [this](const QString& message) {
            if (!playlist_) note_->show(QStringLiteral("Couldn't load this: ") + message);
        });
}

void PlaylistPage::show(const PlaylistWithSongs& playlist) {
    playlist_ = playlist;
    const Playlist& p = playlist.playlist;
    const QString coverArt = p.coverArt ? QString::fromStdString(*p.coverArt) : QString();
    if (env_.shell && !coverArt.isEmpty()) env_.shell->claimBackdrop(this, coverArt);
    case_->setAlbum(playlistCase(p));
    name_->setText(QString::fromStdString(p.name));
    content_->setVisible(true);
    showSongs();
    fadeIn(content_, reveal_);
}

void PlaylistPage::showSongs() {
    const std::vector<Song>& songs = playlist_->songs;
    // The facts come from the songs themselves, as the old app does, not from the playlist's own totals.
    const int seconds = std::accumulate(songs.begin(), songs.end(), 0,
                                        [](int sum, const Song& s) { return sum + s.durationSec.value_or(0); });
    facts_->setText(songsAndLength(static_cast<int>(songs.size()), seconds));
    list_->setCount(static_cast<int>(songs.size()));
    list_->refresh();
    if (songs.empty()) note_->show(QStringLiteral("No songs in this playlist yet"));
    else note_->hide();
    place();
}

void PlaylistPage::move(int from, int to) {
    if (!playlist_) return;
    std::vector<Song>& songs = playlist_->songs;
    const int count = static_cast<int>(songs.size());
    if (from < 0 || from >= count || to < 0 || to >= count) return;
    Song song = std::move(songs[static_cast<size_t>(from)]);
    songs.erase(songs.begin() + from);
    songs.insert(songs.begin() + to, std::move(song));
    showSongs();
    std::vector<std::string> ids;
    for (const Song& s : songs) ids.push_back(s.id);
    env_.library.reorderPlaylist(playlist_->playlist, std::move(ids));
}

void PlaylistPage::remove(int index) {
    if (!playlist_ || index < 0 || index >= static_cast<int>(playlist_->songs.size())) return;
    playlist_->songs.erase(playlist_->songs.begin() + index);
    showSongs();
    env_.library.removeFromPlaylist(playlist_->playlist, index);
}

void PlaylistPage::rename(const QString& name) {
    if (!playlist_) return;
    env_.library.renamePlaylist(playlist_->playlist, name);
    playlist_->playlist.name = name.toStdString();
    name_->setText(name);
    place();
}

void PlaylistPage::confirmDelete() {
    if (!playlist_) return;
    // the old app deletes at once; a playlist is gone for good, so here it asks first.
    const Playlist playlist = playlist_->playlist;
    Dialog* dialog = Dialog::open(env_.ui, delete_, QStringLiteral("Delete %1?").arg(QString::fromStdString(playlist.name)), 360);
    if (!dialog) return;
    dialog->body()->setHeight(0);
    PillButton* cancel = dialog->addButton(QStringLiteral("Cancel"), false);
    PillButton* confirm = dialog->addButton(QStringLiteral("Delete"), true);
    confirm->setObjectName(QStringLiteral("deleteConfirm"));
    connect(cancel, &Pressable::clicked, dialog, &Dialog::close);
    connect(confirm, &Pressable::clicked, dialog, [this, dialog, playlist, self = QPointer<PlaylistPage>(this)] {
        dialog->close();
        if (!self) return;
        PageEnv& env = env_;
        env.library.deletePlaylist(playlist, this, [&env] { env.back(); });
    });
}

void PlaylistPage::playingChanged() {
    std::string now = playingSongId(env_);
    if (now == playing_) return;
    playing_ = std::move(now);
    list_->refresh();
}

QString PlaylistPage::note() const { return note_->text(); }

bool PlaylistPage::pageKey(int key) { return content_->isVisible() && list_->scrollKey(key); }

void PlaylistPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) place();
}

void PlaylistPage::place() {
    const double top = chromeTop() + TOP_EXTRA;
    const double bottom = chromeBottom() + BOTTOM_EXTRA;
    content_->setSize(size());
    const double sideW = std::floor(width() * SIDE_SHARE);
    const double inner = std::max(0.0, sideW - SIDE_START - SIDE_END);

    // The buttons in a row, carried onto another line when the column is too narrow for them all.
    PillButton* const buttons[] = {play_, shuffle_, rename_, delete_};
    std::vector<QPointF> spots;
    double x = 0;
    double rowY = 0;
    for (PillButton* button : buttons) {
        if (x > 0 && x + button->implicitWidth() > inner) {
            x = 0;
            rowY += button->implicitHeight() + BUTTON_SPACING;
        }
        spots.emplace_back(x, rowY);
        x += button->implicitWidth() + BUTTON_SPACING;
    }
    const double buttonsH = rowY + play_->implicitHeight();

    // Name, facts and buttons need this much under the case; the case shrinks rather than push them off screen.
    name_->setWidth(inner);
    const double below = NAME_GAP + name_->implicitHeight() + FACTS_GAP + facts_->implicitHeight() + BUTTONS_GAP + buttonsH;
    const double room = std::max(0.0, height() - top - chromeBottom() - below - BUTTONS_GAP);
    const double caseH = std::min(inner * cd::CASE_H / cd::CASE_W, room);
    const double caseW = caseH * cd::CASE_W / cd::CASE_H;

    side_->setPosition(QPointF(SIDE_START, top));
    side_->setSize(QSizeF(inner, caseH + below));
    case_->setSize(QSizeF(caseW, caseH));
    double y = caseH + NAME_GAP;
    name_->setPosition(QPointF(0, y));
    y += name_->implicitHeight() + FACTS_GAP;
    facts_->setPosition(QPointF(0, y));
    facts_->setWidth(inner);
    y += facts_->implicitHeight() + BUTTONS_GAP;
    for (size_t i = 0; i < spots.size(); ++i) buttons[i]->setPosition(spots[i] + QPointF(0, y));

    // The grid's own gutter is LIST_END on both sides, so it starts that much left of where its tiles should begin.
    const double listX = sideW + LIST_START - LIST_END;
    list_->setPosition(QPointF(listX, 0));
    list_->setSize(QSizeF(std::max(0.0, width() - listX), height()));
    list_->setPadding(top, bottom);

    note_->place(top, chromeBottom());
    if (note_->isVisible()) note_->setX(listX + (list_->width() - note_->width()) / 2);
}

}  // namespace apollo::ui
