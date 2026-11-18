// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/album_page.hpp"

#include <QFontMetricsF>
#include <algorithm>
#include <cmath>
#include <random>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/case_flight.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/album_parts.hpp"
#include "apollo/ui/pages/album_tracks.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_view.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/shared_elements.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Pages AlbumPage, a booklet spread: 8 px under the top chrome, 4 px above the player bar. The left 46 % holds
// the case (2.12 : 1), the title (34 px on 38 px lines, three lines at most, 22 px under the case), the facts (6 px
// under it, 16 px above the buttons) and the buttons (10 px apart), 28 px in from the left and 12 px from the tiles.
constexpr double TOP_ROOM = 8;
constexpr double BOTTOM_ROOM = 4;
constexpr double LEFT_SHARE = 0.46;
constexpr double LEFT_START = 28;
constexpr double LEFT_END = 12;
constexpr double CASE_RATIO = 2.12;
constexpr double TITLE_TOP = 22;
constexpr double TITLE_SIZE = 34;
constexpr double TITLE_LINE = 38;
constexpr int TITLE_LINES = 3;
constexpr double FACTS_TOP = 6;
constexpr double FACTS_BOTTOM = 16;
constexpr double ACTION_SPACING = 10;
constexpr double HEART_SIZE = 38;
// The right 54 %: 4 px in from the left and 16 px from the window's edge; inside, the grid keeps 4 px left, 14 px
// right, 4 px above and 24 px below, with tiles of at least 220 px, 10 px apart both ways.
constexpr double RIGHT_START = 4;
constexpr double RIGHT_END = 16;
constexpr double GRID_START = 4;
constexpr double GRID_END = 14;
constexpr double GRID_TOP = 4;
constexpr double GRID_BOTTOM = 24;
constexpr double MIN_TILE = 220;
constexpr double TILE_GAP = 10;
// "Disc N" and the closing facts span the grid, 6 px in and 12 px down.
constexpr double LINE_INSET = 6;
constexpr double LINE_TOP = 12;
// The disc rising out of the tray: 84.5 % of the tray's width, 0.6 of its size to the right and 0.25 up, fading
// out while growing 8 %.
constexpr double LIFT_DISC = 0.845;
constexpr double LIFT_RIGHT = 0.6;
constexpr double LIFT_UP = 0.25;
constexpr double LIFT_GROW = 0.08;

QString qs(const std::optional<std::string>& s) { return s ? QString::fromStdString(*s) : QString(); }

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

QFont titleFont() {
    QFont font = type::display();
    font.setPointSizeF(TITLE_SIZE * 0.75);  // px to pt, as theme.cpp
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * TITLE_SIZE);
    return font;
}

QFont artistFont(bool hovered) {
    QFont font = type::body();
    font.setUnderline(hovered);
    return font;
}

/// Shows the tile's song's heart and rating as the library knows them, and writes the tile's own changes through
/// it (context_menu.hpp's showMarks / followMarks, for tiles).
void followMarks(PageEnv& env, TrackTile* tile) {
    auto show = [&env, tile] {
        tile->setStarred(env.library.isStarred(tile->song().id, tile->song().starred));
        tile->setRating(env.library.ratingOf(tile->song().id, tile->song().userRating));
    };
    show();
    QObject::connect(tile, &TrackTile::starToggled, tile, [&env, tile](bool on) {
        env.library.setStarred(StarTargets{.songIds = {tile->song().id}}, on);
    });
    QObject::connect(tile, &TrackTile::rated, tile, [&env, tile](int rating) { env.library.rateSong(tile->song().id, rating); });
    QObject::connect(&env.library, &LibraryData::marksChanged, tile, [tile, show](const QString& id) {
        if (id.toStdString() == tile->song().id) show();
    });
}

}  // namespace

AlbumPage::AlbumPage(PageEnv& env, const QString& albumId, QQuickItem* parent)
    : Page(parent), env_(env), albumId_(albumId) {
    body_ = new QQuickItem(this);
    body_->setOpacity(0);
    reveal_ = new Tween(0, [this](double v) { body_->setOpacity(v); }, this);

    error_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    error_->setVisible(false);

    // Only "is this album spinning" matters to the disc (Pages: spinning).
    spin_ = new cd::DiscSpin(this);
    lift_ = new Tween(0, [this](double) { placeLift(); }, this);

    connect(this, &Page::chromeChanged, this, &QQuickItem::polish);
    connect(&env_.player, &services::PlayerActions::stateChanged, this, &AlbumPage::showPlaying);
    connect(&env_.library, &LibraryData::changed, this, [this] {
        env_.library.album(albumId_, this, [this](const AlbumWithSongs& album) { show(album); });
    });
    connect(&env_.library, &LibraryData::marksChanged, this, [this](const QString& id) {
        if (state_ == State::Ready && id.toStdString() == album_.album.id) restyleHeart();
    });
    if (env_.flight) connect(env_.flight, &cd::CaseFlight::changed, this, &AlbumPage::followFlight);
    showPlaying();

    env_.library.album(
        albumId_, this, [this](const AlbumWithSongs& album) { show(album); },
        [this](const QString& message) { fail(message); });
}

void AlbumPage::show(const AlbumWithSongs& album) {
    const bool first = state_ != State::Ready;
    album_ = album;
    state_ = State::Ready;
    error_->setVisible(false);
    if (env_.shell && album_.album.coverArt) env_.shell->claimBackdrop(this, qs(album_.album.coverArt));
    if (!case_) buildSpread();
    case_->setAlbum(album_.album);
    liftDisc_->setCover(qs(album_.album.coverArt));
    liftDisc_->setPrint(QString::fromStdString(album_.album.name));
    title_->setText(QString::fromStdString(album_.album.name));
    artistText_->setText(qs(album_.album.artist));
    artistLink_->setVisible(album_.album.artist.has_value());
    artistLink_->setEnabled(album_.album.artistId.has_value());
    const QString facts = album_tracks::facts(album_);
    facts_->setText(album_.album.artist ? QStringLiteral(" · ") + facts : facts);
    restyleHeart();
    buildTracks();
    tilesUnlit_ = true;
    showPlaying();
    if (first) {
        reveal_->to(1, motion::MOVE);
        followFlight();
    }
    polish();
}

void AlbumPage::fail(const QString& message) {
    if (state_ == State::Ready) return;  // keep showing what we have
    state_ = State::Failed;
    error_->setText(QStringLiteral("Couldn't load this: ") + message);
    error_->setVisible(true);
    polish();
}

void AlbumPage::buildSpread() {
    // The opened case: lid swinging open as the page arrives, its disc lifting out of the tray when a song starts.
    case_ = new cd::JewelCase(env_.ui, body_);
    case_->setFitOpen(true);
    case_->setTrayDisc(true);
    case_->setDiscSpin(spin_);
    // An album tile's case flies in to become this one (Pages shared "case-<id>"); the Home shelf uses the
    // CaseFlight instead and tags nothing, so the two never meet.
    shared::tag(case_, QStringLiteral("case-%1").arg(albumId_));
    liftDisc_ = new cd::Disc(env_.ui, body_);
    liftDisc_->setVisible(false);
    if (env_.flight) env_.flight->attachPage(albumId_, case_, spin_);

    title_ = new ClampedText(titleFont(), colors::OnBg, TITLE_LINES, TITLE_LINE, body_);

    // The facts line starts with the artist's name, which opens their page; underlined while the pointer is on it.
    artistLink_ = new Pressable(body_);
    artistText_ = new Text(QString(), artistFont(false), colors::OnTintMuted, artistLink_);
    connect(artistLink_, &Pressable::clicked, this, &AlbumPage::openArtist);
    connect(artistLink_, &Pressable::hoveredChanged, this, [this](bool hovered) {
        artistText_->setFont(artistFont(hovered));
        artistText_->setColor(hovered ? colors::OnBg : colors::OnTintMuted);
    });
    facts_ = new Text(QString(), type::body(), colors::OnTintMuted, body_);

    actions_ = new QQuickItem(body_);
    playButton_ = new PillButton(env_.ui, QStringLiteral("Play"), true, QStringLiteral("play_arrow"), actions_);
    shuffleButton_ = new PillButton(env_.ui, QStringLiteral("Shuffle"), false, QString(), actions_);
    mixButton_ = new PillButton(env_.ui, QStringLiteral("Instant mix"), false, QStringLiteral("shuffle"), actions_);
    heart_ = new IconButton(env_.ui, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), actions_,
                            HEART_SIZE, HEART_SIZE * 0.55);
    stars_ = new player::RatingStars(actions_);
    connect(playButton_, &Pressable::clicked, this, [this] { play(0); });
    connect(shuffleButton_, &Pressable::clicked, this, &AlbumPage::playShuffled);
    connect(mixButton_, &Pressable::clicked, this, &AlbumPage::mix);
    connect(heart_, &Pressable::clicked, this, [this] {
        const bool starred = env_.library.isStarred(album_.album.id, album_.album.starred);
        env_.library.setStarred(StarTargets{.albumIds = {album_.album.id}}, !starred);
        restyleHeart();
    });
    connect(stars_, &player::RatingStars::rated, this, [this](int rating) {
        env_.library.rateAlbum(album_.album.id, rating);
        restyleHeart();
    });

    // The tracklist, in its own scroller on the right.
    scroll_ = new ScrollView(body_);
    scroll_->setGutter(0);
    scroll_->setPadding(GRID_TOP, GRID_BOTTOM);
}

void AlbumPage::buildTracks() {
    for (QQuickItem* line : lines_) delete line;
    lines_.clear();
    tiles_.clear();
    discHeadings_.clear();

    QQuickItem* content = scroll_->content();
    for (const album_tracks::Line& line : album_tracks::lines(album_.songs)) {
        if (line.kind == album_tracks::Line::Kind::Disc) {
            auto* heading = new Text(QStringLiteral("Disc %1").arg(line.value), type::label(), colors::OnBgMuted, content);
            discHeadings_.push_back(heading);
            lines_.push_back(heading);
            continue;
        }
        const int index = line.value;
        auto* tile = new TrackTile(env_.ui, content);
        tile->setSong(album_.songs[static_cast<size_t>(index)], album_.album.artist);
        followMarks(env_, tile);
        connect(tile, &Pressable::clicked, this, [this, index] { play(index); });
        connect(tile, &ContextPressable::contextRequested, this, [this, tile](QPointF at) {
            ContextMenu::open(env_.ui, tile, at, menus::forSong(env_, tile->song(), tile));
        });
        tiles_.push_back(tile);
        lines_.push_back(tile);
    }

    if (!footer_) footer_ = new Text(QString(), type::label(), colors::OnBgMuted, content);
    QStringList closing{album_tracks::songCount(static_cast<int>(album_.songs.size())),
                        formatDuration(album_tracks::totalSeconds(album_.songs))};
    if (const QString format = album_tracks::format(album_.songs); !format.isEmpty()) closing << format;
    footer_->setText(closing.join(QStringLiteral(" · ")));
}

void AlbumPage::play(int index) {
    if (album_.songs.empty()) return;
    env_.player.playQueue(album_.songs, std::clamp(index, 0, static_cast<int>(album_.songs.size()) - 1));
    played();
}

void AlbumPage::playShuffled() {
    if (album_.songs.empty()) return;
    std::vector<Song> songs = album_.songs;
    std::shuffle(songs.begin(), songs.end(), std::mt19937{std::random_device{}()});
    env_.player.playQueue(songs, 0);
    played();
}

void AlbumPage::mix() {
    if (state_ != State::Ready) return;
    env_.player.mixFrom(album_.album.id, SeedType::Album, album_.album.name);
}

void AlbumPage::openArtist() {
    if (album_.album.artistId) env_.open(Dest{Dest::Kind::Artist, QString::fromStdString(*album_.album.artistId)});
}

// Any play lifts the disc out of the tray; Now Playing opens straight away rather than after it.
void AlbumPage::played() {
    lift_->jump(0);
    lift_->to(1, motion::MOVE);
    if (env_.shell) {
        env_.shell->setLyrics(false, false);
        env_.shell->setNowPlaying(true);
    }
}

void AlbumPage::placeLift() {
    if (!case_) return;
    const double t = lift_->value();
    const bool lifting = t > 0 && t < 1;
    case_->setTrayDisc(!lifting);
    liftDisc_->setVisible(lifting);
    // It turns only while it shows, so a page left open asks for no frames.
    liftDisc_->setPlaying(lifting);
    if (!lifting) return;
    // The tray is the right half of the open case; the disc rises out of it and slides away.
    const QRectF box(case_->position(), case_->size());
    const double d = box.width() / 2 * LIFT_DISC;
    const QPointF centre(box.left() + box.width() * 0.75, box.center().y());
    liftDisc_->setPosition(QPointF(std::round(centre.x() - d / 2 + t * d * LIFT_RIGHT),
                                   std::round(centre.y() - d / 2 - t * d * LIFT_UP)));
    liftDisc_->setSize(QSizeF(d, d));
    liftDisc_->setOpacity(1 - t);
    liftDisc_->setScale(1 + t * LIFT_GROW);
}

// While the case flies in from the shelf the page's own copy stays hidden; once it has landed (or straight away
// without a flight) the lid opens, picking up wherever the flying one handed it over.
void AlbumPage::followFlight() {
    if (!case_) return;
    const bool hidden = env_.flight && env_.flight->hidesOnPage(albumId_);
    case_->setOpacity(hidden ? 0 : 1);
    if (!hidden) case_->lidTo(1);
}

// Lights the playing song's tile and turns the disc while this album plays; position ticks also arrive here, so
// only a new song or a play/pause changes anything.
void AlbumPage::showPlaying() {
    const services::PlayerState state = env_.player.state();
    std::optional<std::string> now;
    const Song* song = state.current();
    if (song) now = song->id;
    spin_->setPlaying(song && song->albumId && QString::fromStdString(*song->albumId) == albumId_ && state.playing);
    if (now == playingId_ && !tilesUnlit_) return;
    playingId_ = now;
    tilesUnlit_ = false;
    for (TrackTile* tile : tiles_) tile->setPlaying(now && tile->song().id == *now);
}

int AlbumPage::playingIndex() const {
    if (!playingId_) return -1;
    for (size_t i = 0; i < tiles_.size(); ++i) {
        if (tiles_[i]->song().id == *playingId_) return static_cast<int>(i);
    }
    return -1;
}

void AlbumPage::restyleHeart() {
    if (!heart_) return;
    const bool starred = env_.library.isStarred(album_.album.id, album_.album.starred);
    heart_->setIcon(starred ? QStringLiteral("favorite") : QStringLiteral("favorite_border"));
    heart_->setTint(starred ? colors::OnBg : colors::OnBgMuted);
    stars_->setRating(env_.library.ratingOf(album_.album.id, album_.album.userRating));
}

bool AlbumPage::pageKey(int key) { return scroll_ && scroll_->scrollKey(key); }

void AlbumPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

void AlbumPage::layoutSpread(double left, double top, double width) {
    case_->setPosition(QPointF(left, top));
    case_->setSize(QSizeF(width, std::round(width / CASE_RATIO)));
    double y = top + case_->height() + TITLE_TOP;

    title_->setPosition(QPointF(left, y));
    title_->setWidth(width);
    y += title_->implicitHeight() + FACTS_TOP;

    // "Artist · 1999 · 12 songs · 48:31": the name keeps up to 60 % of the line, the rest is cut short.
    double x = left;
    const double factsH = lineHeight(type::body());
    if (artistLink_->isVisible()) {
        artistText_->setWidth(std::min(artistText_->implicitWidth(), width * 0.6));
        artistLink_->setPosition(QPointF(x, y));
        artistLink_->setSize(QSizeF(artistText_->width(), factsH));
        x += artistText_->width();
    }
    facts_->setPosition(QPointF(x, y));
    facts_->setWidth(std::min(facts_->implicitWidth(), std::max(0.0, left + width - x)));
    y += factsH + FACTS_BOTTOM;

    // Buttons in a row sharing a centre line; when the column is too narrow the rest go on a second row.
    double rowH = 0;
    for (QQuickItem* button : actions_->childItems()) rowH = std::max(rowH, button->implicitHeight());
    double bx = 0;
    double by = 0;
    for (QQuickItem* button : actions_->childItems()) {
        const double w = button->implicitWidth() > 0 ? button->implicitWidth() : button->width();
        const double h = button->implicitHeight() > 0 ? button->implicitHeight() : button->height();
        if (bx > 0 && bx + w > width) {
            bx = 0;
            by += rowH + ACTION_SPACING;
        }
        button->setPosition(QPointF(bx, by + std::round((rowH - h) / 2)));
        button->setSize(QSizeF(w, h));
        bx += w + ACTION_SPACING;
    }
    actions_->setPosition(QPointF(left, y));
    actions_->setSize(QSizeF(width, by + rowH));
}

void AlbumPage::layoutTracks() {
    const double width = std::max(0.0, scroll_->content()->width() - GRID_START - GRID_END);
    const virtual_layout::Grid grid =
        virtual_layout::grid(width, MIN_TILE, TILE_GAP, TILE_GAP, [](double) { return TrackTile::HEIGHT; });
    double y = 0;
    int column = 0;
    // A full-width line (a heading, the closing facts) starts a row of its own.
    auto fullLine = [&](QQuickItem* line) {
        if (column > 0) y += grid.stride;
        column = 0;
        line->setPosition(QPointF(GRID_START + LINE_INSET, y + LINE_TOP));
        line->setWidth(std::max(0.0, width - LINE_INSET));
        y += LINE_TOP + line->implicitHeight() + TILE_GAP;
    };
    for (QQuickItem* line : lines_) {
        auto* tile = qobject_cast<TrackTile*>(line);
        if (!tile) {
            fullLine(line);
            continue;
        }
        tile->setPosition(QPointF(GRID_START + column * (grid.tileWidth + TILE_GAP), y));
        tile->setSize(QSizeF(grid.tileWidth, TrackTile::HEIGHT));
        if (++column == grid.columns) {
            column = 0;
            y += grid.stride;
        }
    }
    fullLine(footer_);
    scroll_->setContentHeight(y - TILE_GAP);
}

void AlbumPage::relayout() { updatePolish(); }

void AlbumPage::updatePolish() {
    body_->setSize(size());
    const double top = chromeTop() + TOP_ROOM;
    const double bottom = chromeBottom() + BOTTOM_ROOM;

    // The error sits in the middle of the room between the bars.
    const double roomH = std::max(0.0, height() - chromeTop() - chromeBottom());
    error_->setWidth(std::min(error_->implicitWidth(), std::max(0.0, width() - 2 * metrics::GUTTER)));
    error_->setPosition(QPointF(std::round((width() - error_->width()) / 2),
                                std::round(chromeTop() + (roomH - error_->implicitHeight()) / 2)));

    if (!case_) return;
    const double split = std::round(width() * LEFT_SHARE);
    layoutSpread(LEFT_START, top, std::max(0.0, split - LEFT_START - LEFT_END));
    placeLift();

    scroll_->setPosition(QPointF(split + RIGHT_START, top));
    scroll_->setSize(QSizeF(std::max(0.0, width() - split - RIGHT_START - RIGHT_END), std::max(0.0, height() - top - bottom)));
    layoutTracks();

    // Pages caseBounds: the flight bringing this album in lands where the case now is.
    if (env_.flight && env_.flight->opening() && env_.flight->album().id == albumId_.toStdString()) {
        env_.flight->setTarget(albumId_, case_->sceneBox());
    }
}

}  // namespace apollo::ui
