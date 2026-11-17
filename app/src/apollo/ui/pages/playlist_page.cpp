// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/playlist_page.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/playlist_parts.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// CollectionPages PlaylistPage: the left column takes 0.36 of the width with 28 before and 12 after it and starts
// chromeTop + 8 down; the name is display 34 sp, 22 below the cover; the facts 6 below that, 16 above the buttons,
// which sit 10 apart. The songs start 4 past the column and stop 16 before the edge, 40 + chromeBottom from the end.
constexpr double SIDE_SHARE = 0.36;
constexpr double SIDE_START = 28;
constexpr double SIDE_END = 12;
constexpr double TOP_EXTRA = 8;
constexpr double NAME_SIZE = 34;
constexpr double NAME_GAP = 22;
constexpr double FACTS_GAP = 6;
constexpr double BUTTONS_GAP = 16;
constexpr double BUTTON_SPACING = 10;
constexpr double LIST_START = 4;
constexpr double LIST_END = 16;
constexpr double BOTTOM_EXTRA = 40;
constexpr double COVER_RADIUS = 10;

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
    cover_ = new CoverImage(env_.ui.covers, side_);
    cover_->setRadius(COVER_RADIUS);
    name_ = new Text(QString(), nameFont(), colors::OnBg, side_);
    facts_ = new Text(QString(), factsFont(), colors::OnTintMuted, side_);
    play_ = new PillButton(env_.ui, QStringLiteral("Play"), true, QStringLiteral("play_arrow"), side_);
    shuffle_ = new PillButton(env_.ui, QStringLiteral("Shuffle"), false, QStringLiteral("shuffle"), side_);
    connect(play_, &Pressable::clicked, this, [this] {
        if (playlist_) playSongs(env_, playlist_->songs, 0);
    });
    connect(shuffle_, &Pressable::clicked, this, [this] {
        if (playlist_) playSongs(env_, playlist_->songs, 0, true);
    });

    list_ = new VirtualList(content_);
    list_->setGutter(LIST_END);
    list_->setRowHeight(SongRow::heightFor(true));
    list_->setDelegate(
        [this](QQuickItem* parent) {
            auto* row = new SongRow(env_.ui, parent);
            row->setShowAlbum(true);
            // The row remembers its position in the playlist (the same song can be in it twice).
            connect(row, &Pressable::clicked, this, [this, row] {
                if (playlist_) playSongs(env_, playlist_->songs, row->property("index").toInt());
            });
            connect(row, &ContextPressable::contextRequested, this, [this, row](QPointF at) {
                ContextMenu::open(env_.ui, row, at, menus::forSong(env_, row->song()));
            });
            connect(row, &SongRow::starToggled, this, [this, row](bool on) {
                env_.library.setStarred(StarTargets{.songIds = {row->song().id}}, on);
            });
            return row;
        },
        [this](QQuickItem* item, int index) {
            auto* row = static_cast<SongRow*>(item);
            const Song& song = playlist_->songs[static_cast<size_t>(index)];
            row->setProperty("index", index);
            row->setSong(song, index + 1);
            row->setStarred(env_.library.isStarred(song.id, song.starred));
            row->setPlaying(!playing_.empty() && song.id == playing_);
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
    cover_->setCover(coverArt);
    name_->setText(QString::fromStdString(p.name));
    // The facts come from the songs themselves, as the old app does, not from the playlist's own totals.
    const int seconds = std::accumulate(playlist.songs.begin(), playlist.songs.end(), 0,
                                        [](int sum, const Song& s) { return sum + s.durationSec.value_or(0); });
    facts_->setText(songsAndLength(static_cast<int>(playlist.songs.size()), seconds));
    list_->setCount(static_cast<int>(playlist.songs.size()));
    content_->setVisible(true);
    if (playlist.songs.empty()) note_->show(QStringLiteral("No songs in this playlist yet"));
    else note_->hide();
    fadeIn(content_, reveal_);
    place();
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

    // Name, facts and buttons need this much under the cover; the cover shrinks rather than push them off screen.
    const double below = NAME_GAP + name_->implicitHeight() + FACTS_GAP + facts_->implicitHeight() + BUTTONS_GAP +
                         play_->implicitHeight();
    const double cover = std::max(0.0, std::min(inner, height() - top - chromeBottom() - below - BUTTONS_GAP));

    side_->setPosition(QPointF(SIDE_START, top));
    side_->setSize(QSizeF(inner, cover + below));
    cover_->setSize(QSizeF(cover, cover));
    double y = cover + NAME_GAP;
    name_->setPosition(QPointF(0, y));
    name_->setWidth(inner);
    y += name_->implicitHeight() + FACTS_GAP;
    facts_->setPosition(QPointF(0, y));
    facts_->setWidth(inner);
    y += facts_->implicitHeight() + BUTTONS_GAP;
    play_->setPosition(QPointF(0, y));
    shuffle_->setPosition(QPointF(play_->implicitWidth() + BUTTON_SPACING, y));

    // The list's own gutter is LIST_END on both sides, so it starts that much left of where its rows should begin.
    const double listX = sideW + LIST_START - LIST_END;
    list_->setPosition(QPointF(listX, 0));
    list_->setSize(QSizeF(std::max(0.0, width() - listX), height()));
    list_->setPadding(top, bottom);

    note_->place(top, chromeBottom());
    if (note_->isVisible()) note_->setX(listX + (list_->width() - note_->width()) / 2);
}

}  // namespace apollo::ui
