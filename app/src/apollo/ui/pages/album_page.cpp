// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/album_page.hpp"

#include <QFontMetricsF>
#include <algorithm>
#include <cmath>
#include <random>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/album_tracks.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// The cover takes a share of the width between these; below WIDE_FROM it sits above the text instead.
constexpr double COVER_SHARE = 0.28;
constexpr double COVER_MIN = 160;
constexpr double COVER_MAX = 260;
constexpr double WIDE_FROM = 600;
constexpr double COVER_RADIUS = 10;
constexpr double COVER_TEXT_GAP = 28;
// Pages AlbumPage: 34 px title, facts 6 px under it and 16 px above the buttons, 10 px between buttons.
constexpr double TITLE_SIZE = 34;
constexpr double ARTIST_GAP = 4;
constexpr double FACTS_GAP = 6;
constexpr double ACTIONS_GAP = 16;
constexpr double ACTION_SPACING = 10;
constexpr double HEART_SIZE = 38;
constexpr double HEADER_BOTTOM = 24;
// "Disc N" and the closing format line: 12 px above, 6 px in from the rows' edge.
constexpr double LINE_TOP = 12;
constexpr double LINE_INSET = 6;
constexpr double LINE_BOTTOM = 4;
constexpr double TOP_ROOM = 8;
constexpr double BOTTOM_ROOM = 24;

QString qs(const std::optional<std::string>& s) { return s ? QString::fromStdString(*s) : QString(); }

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

QFont titleFont() {
    QFont font = type::display();
    font.setPointSizeF(TITLE_SIZE * 0.75);  // px to pt, as theme.cpp
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * TITLE_SIZE);
    return font;
}

}  // namespace

AlbumPage::AlbumPage(PageEnv& env, const QString& albumId, QQuickItem* parent)
    : Page(parent), env_(env), albumId_(albumId) {
    scroll_ = new ScrollView(this);
    scroll_->setGutter(metrics::GUTTER);
    scroll_->setOpacity(0);
    reveal_ = new Tween(0, [this](double v) { scroll_->setOpacity(v); }, this);

    error_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    error_->setVisible(false);

    connect(this, &Page::chromeChanged, this, &QQuickItem::polish);
    connect(&env_.player, &services::PlayerActions::stateChanged, this, &AlbumPage::showPlaying);
    connect(&env_.library, &LibraryData::changed, this, [this] {
        env_.library.album(albumId_, this, [this](const AlbumWithSongs& album) { show(album); });
    });
    connect(&env_.library, &LibraryData::marksChanged, this, [this](const QString& id) {
        if (state_ == State::Ready && id.toStdString() == album_.album.id) restyleHeart();
    });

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
    if (!header_) buildHeader();
    title_->setText(QString::fromStdString(album_.album.name));
    artistText_->setText(qs(album_.album.artist));
    artistLink_->setVisible(album_.album.artist.has_value());
    artistLink_->setEnabled(album_.album.artistId.has_value());
    facts_->setText(album_tracks::facts(album_));
    cover_->setCover(qs(album_.album.coverArt), QString::fromStdString(album_.album.name), qs(album_.album.artist));
    restyleHeart();
    buildTracks();
    rowsUnlit_ = true;
    showPlaying();
    if (first) reveal_->to(1, motion::MOVE);
    polish();
}

void AlbumPage::fail(const QString& message) {
    if (state_ == State::Ready) return;  // keep showing what we have
    state_ = State::Failed;
    error_->setText(QStringLiteral("Couldn't load this: ") + message);
    error_->setVisible(true);
    polish();
}

void AlbumPage::buildHeader() {
    QQuickItem* content = scroll_->content();
    header_ = new QQuickItem(content);
    cover_ = new CoverImage(env_.ui.covers, header_);
    cover_->setRadius(COVER_RADIUS);
    title_ = new Text(QString(), titleFont(), colors::OnBg, header_);

    // The artist's name opens their page; underlined while the pointer is on it.
    artistLink_ = new Pressable(header_);
    artistText_ = new Text(QString(), type::title(), colors::OnBg, artistLink_);
    connect(artistLink_, &Pressable::clicked, this, &AlbumPage::openArtist);
    connect(artistLink_, &Pressable::hoveredChanged, this, [this](bool hovered) {
        QFont font = type::title();
        font.setUnderline(hovered);
        artistText_->setFont(font);
    });

    facts_ = new Text(QString(), type::body(), colors::OnTintMuted, header_);

    actions_ = new QQuickItem(header_);
    playButton_ = new PillButton(env_.ui, QStringLiteral("Play"), true, QStringLiteral("play_arrow"), actions_);
    shuffleButton_ = new PillButton(env_.ui, QStringLiteral("Shuffle"), false, QStringLiteral("shuffle"), actions_);
    mixButton_ = new PillButton(env_.ui, QStringLiteral("Instant mix"), false, QString(), actions_);
    heart_ = new IconButton(env_.ui, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), actions_,
                            HEART_SIZE, HEART_SIZE * 0.55);
    connect(playButton_, &Pressable::clicked, this, [this] { play(0); });
    connect(shuffleButton_, &Pressable::clicked, this, &AlbumPage::playShuffled);
    connect(mixButton_, &Pressable::clicked, this, &AlbumPage::mix);
    // Pages AlbumPage: the album's heart and stars follow the buttons.
    stars_ = new player::RatingStars(actions_);
    connect(heart_, &Pressable::clicked, this, [this] {
        const bool starred = env_.library.isStarred(album_.album.id, album_.album.starred);
        env_.library.setStarred(StarTargets{.albumIds = {album_.album.id}}, !starred);
        restyleHeart();
    });
    connect(stars_, &player::RatingStars::rated, this, [this](int rating) {
        env_.library.rateAlbum(album_.album.id, rating);
        restyleHeart();
    });
}

void AlbumPage::buildTracks() {
    for (QQuickItem* line : lines_) delete line;
    lines_.clear();
    rows_.clear();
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
        const Song& song = album_.songs[static_cast<size_t>(index)];
        auto* row = new SongRow(env_.ui, content);
        row->setSong(song, song.track.value_or(index + 1));
        showMarks(env_, row);
        followMarks(env_, row);
        connect(row, &Pressable::clicked, this, [this, index] { play(index); });
        connect(row, &ContextPressable::contextRequested, this, [this, row](QPointF at) {
            ContextMenu::open(env_.ui, row, at, menus::forSong(env_, row->song(), row));
        });
        rows_.push_back(row);
        lines_.push_back(row);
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
}

void AlbumPage::playShuffled() {
    if (album_.songs.empty()) return;
    std::vector<Song> songs = album_.songs;
    std::shuffle(songs.begin(), songs.end(), std::mt19937{std::random_device{}()});
    env_.player.playQueue(songs, 0);
}

void AlbumPage::mix() {
    if (state_ != State::Ready) return;
    env_.player.mixFrom(album_.album.id, SeedType::Album, album_.album.name);
}

void AlbumPage::openArtist() {
    if (album_.album.artistId) env_.open(Dest{Dest::Kind::Artist, QString::fromStdString(*album_.album.artistId)});
}

// Lights the playing song's row; position ticks also arrive here, so only a new song changes anything.
void AlbumPage::showPlaying() {
    const services::PlayerState state = env_.player.state();
    std::optional<std::string> now;
    if (const Song* song = state.current()) now = song->id;
    if (now == playingId_ && !rowsUnlit_) return;
    playingId_ = now;
    rowsUnlit_ = false;
    for (SongRow* row : rows_) row->setPlaying(now && row->song().id == *now);
}

int AlbumPage::playingIndex() const {
    if (!playingId_) return -1;
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (rows_[i]->song().id == *playingId_) return static_cast<int>(i);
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

bool AlbumPage::pageKey(int key) { return scroll_->scrollKey(key); }

void AlbumPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

double AlbumPage::layoutHeader(double width) {
    // Buttons in a row; the heart is a little shorter than the pills, so all share a centre line.
    double x = 0;
    double rowH = 0;
    for (QQuickItem* button : actions_->childItems()) rowH = std::max(rowH, button->implicitHeight());
    for (QQuickItem* button : actions_->childItems()) {
        const double w = button->implicitWidth() > 0 ? button->implicitWidth() : button->width();
        const double h = button->implicitHeight() > 0 ? button->implicitHeight() : button->height();
        button->setPosition(QPointF(x, std::round((rowH - h) / 2)));
        button->setSize(QSizeF(w, h));
        x += w + ACTION_SPACING;
    }
    actions_->setSize(QSizeF(std::max(0.0, x - ACTION_SPACING), rowH));

    const bool wide = width >= WIDE_FROM;
    const double side = wide ? std::clamp(std::round(width * COVER_SHARE), COVER_MIN, COVER_MAX)
                             : std::min(width, COVER_MAX);
    cover_->setPosition(QPointF(0, 0));
    cover_->setSize(QSizeF(side, side));

    const double titleH = lineHeight(titleFont());
    const double artistH = artistLink_->isVisible() ? lineHeight(type::title()) + ARTIST_GAP : 0;
    const double factsH = lineHeight(type::body());
    const double textH = titleH + artistH + FACTS_GAP + factsH + ACTIONS_GAP + rowH;

    // Wide: the text column sits right of the cover, its buttons level with the cover's bottom edge.
    // Narrow: everything stacks under the cover.
    const double textX = wide ? side + COVER_TEXT_GAP : 0;
    const double textW = std::max(0.0, width - textX);
    double y = wide ? std::max(0.0, side - textH) : side + COVER_TEXT_GAP;

    title_->setPosition(QPointF(textX, y));
    title_->setWidth(textW);
    y += titleH;
    if (artistLink_->isVisible()) {
        y += ARTIST_GAP;
        artistText_->setWidth(std::min(artistText_->implicitWidth(), textW));
        artistLink_->setPosition(QPointF(textX, y));
        artistLink_->setSize(QSizeF(artistText_->width(), lineHeight(type::title())));
        y += lineHeight(type::title());
    }
    y += FACTS_GAP;
    facts_->setPosition(QPointF(textX, y));
    facts_->setWidth(textW);
    y += factsH + ACTIONS_GAP;
    actions_->setPosition(QPointF(textX, y));
    y += rowH;

    const double height = wide ? std::max(side, y) : y;
    header_->setSize(QSizeF(width, height));
    return height;
}

void AlbumPage::relayout() { updatePolish(); }

void AlbumPage::updatePolish() {
    scroll_->setSize(size());
    scroll_->setPadding(chromeTop() + TOP_ROOM, chromeBottom() + BOTTOM_ROOM);

    // The error sits in the middle of the room between the bars.
    const double roomTop = chromeTop();
    const double roomH = std::max(0.0, height() - chromeTop() - chromeBottom());
    error_->setWidth(std::min(error_->implicitWidth(), std::max(0.0, width() - 2 * metrics::GUTTER)));
    error_->setPosition(QPointF(std::round((width() - error_->width()) / 2),
                                std::round(roomTop + (roomH - error_->implicitHeight()) / 2)));

    if (!header_) return;
    const double width = scroll_->content()->width();
    double y = layoutHeader(width) + HEADER_BOTTOM;
    const double rowH = SongRow::heightFor(false);
    for (QQuickItem* line : lines_) {
        if (auto* row = qobject_cast<SongRow*>(line)) {
            row->setPosition(QPointF(0, y));
            row->setSize(QSizeF(width, rowH));
            y += rowH;
        } else {
            y += LINE_TOP;
            line->setPosition(QPointF(LINE_INSET, y));
            y += line->implicitHeight() + LINE_BOTTOM;
        }
    }
    y += LINE_TOP;
    footer_->setPosition(QPointF(LINE_INSET, y));
    footer_->setWidth(std::max(0.0, width - LINE_INSET));
    y += footer_->implicitHeight();
    scroll_->setContentHeight(y);
}

}  // namespace apollo::ui
