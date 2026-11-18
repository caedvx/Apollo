// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/songs_runs.hpp"

#include <QFontMetricsF>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <ranges>

#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/album_parts.hpp"
#include "apollo/ui/pages/album_tracks.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// SongsPage AlbumRun: glassCard(28) with 20 padding; a 184 px column holding a 184 × 164 case, the album title
// (section type, two lines at most) 12 below it and "artist · year" (two lines at most); 24 between the column and
// the tracks, which sit 2 apart.
constexpr double CARD_RADIUS = 28;
constexpr double CARD_PAD = 20;
constexpr double COLUMN_W = 184;
constexpr double CASE_H = 164;
constexpr double TITLE_GAP = 12;
constexpr int TEXT_LINES = 2;
constexpr double COLUMN_GAP = 24;
constexpr double TRACK_GAP = 2;

// SongsPage RunTrack: 10 px in at both sides, 12 px corners; a 30 px number column, the title with 12 px after it,
// an 88 px box for the stars, 34 px for the 30 px heart and 48 px for the time, set flush right.
constexpr double TRACK_PAD = 10;
constexpr double TRACK_RADIUS = 12;
constexpr double NUMBER_W = 30;
constexpr double TITLE_END = 12;
constexpr double STARS_BOX = 88;
constexpr double HEART_BOX = 34;
constexpr double HEART = 30;
constexpr double TIME_W = 48;
// The playing row's light and mark, as a playing SongRow's.
constexpr double PLAYING_ALPHA = 0.08;
constexpr double MARK = 16;

QString qs(const std::string& text) { return QString::fromStdString(text); }

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

QFont titleFont(bool playing) {
    QFont font = type::body();
    if (playing) font.setWeight(QFont::DemiBold);
    return font;
}

QString runTitle(const Song& first) { return qs(first.album.value_or(std::string())); }

QString runDetail(const Song& first) {
    QStringList parts;
    if (first.artist) parts << qs(*first.artist);
    if (first.year) parts << QString::number(*first.year);
    return parts.join(QStringLiteral(" · "));
}

/// Height of a the old UI toolkit Text of up to `maxLines`: even an empty one takes a line.
double textHeight(const QString& text, const QFont& font, int maxLines) {
    const auto lines = album_tracks::wrap(text, font, COLUMN_W, maxLines).size();
    return static_cast<double>(std::max<qsizetype>(1, lines)) * lineHeight(font);
}

}  // namespace

// --- RunList ---

RunList::RunList(QQuickItem* parent) : VirtualView(parent) { setOverscan(1); }

void RunList::setHeights(std::vector<double> heights) {
    heights_ = std::move(heights);
    tops_.resize(heights_.size());
    double y = 0;
    for (size_t i = 0; i < heights_.size(); ++i) {
        tops_[i] = y;
        y += heights_[i] + gap_;
    }
    setCount(static_cast<int>(heights_.size()));
}

void RunList::setGap(double gap) {
    gap_ = gap;
    setHeights(std::move(heights_));
}

double RunList::top(int index) const {
    if (index < 0 || index >= static_cast<int>(tops_.size())) return 0;
    return tops_[static_cast<size_t>(index)];
}

double RunList::itemsHeight() const { return heights_.empty() ? 0 : tops_.back() + heights_.back(); }

virtual_layout::Range RunList::itemsIn(double top, double bottom, int overscan) const {
    const int count = static_cast<int>(heights_.size());
    // The tops are sorted, so binary searches find the first item reaching below `top` and the first one starting at
    // or after `bottom`.
    const auto indexes = std::views::iota(0, count);
    const auto above = [&](int i) { return tops_[static_cast<size_t>(i)] + heights_[static_cast<size_t>(i)] <= top; };
    const int first = static_cast<int>(std::ranges::partition_point(indexes, above) - indexes.begin());
    const auto end = std::lower_bound(tops_.begin(), tops_.end(), bottom);
    const int last = static_cast<int>(end - tops_.begin());
    return {std::max(0, first - overscan), std::min(count, std::max(first, last) + overscan)};
}

QRectF RunList::itemRect(int index) const {
    const auto i = static_cast<size_t>(index);
    return {0, tops_[i], content()->width(), heights_[i]};
}

// --- RunTrack ---

RunTrack::RunTrack(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
    highlight_ = new RoundedRect(this);
    highlight_->setRadius(TRACK_RADIUS);
    highlight_->setColor(colors::white(PLAYING_ALPHA));
    highlight_->setVisible(false);
    hover_ = new HoverBackground(this, TRACK_RADIUS);
    number_ = new Text(QString(), type::num(), colors::OnBgMuted, this);
    playingMark_ = new Icon(QStringLiteral("equalizer"), colors::OnBg, MARK, this);
    playingMark_->setVisible(false);
    title_ = new Text(QString(), titleFont(false), colors::OnBg, this);
    stars_ = new player::RatingStars(this);
    heart_ = new IconButton(ui, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), this, HEART,
                            HEART * 0.55);
    duration_ = new Text(QString(), type::num(), colors::OnBgMuted, this);
    connect(stars_, &player::RatingStars::rated, this, [this](int rating) {
        setRating(rating);
        emit rated(rating);
    });
    connect(heart_, &Pressable::clicked, this, [this] {
        setStarred(!starred_);
        emit starToggled(starred_);
    });
    connect(this, &Pressable::hoveredChanged, this, &RunTrack::restyle);
    restyle();
}

void RunTrack::setSong(const Song& song) {
    song_ = song;
    number_->setText(song.track ? QString::number(*song.track) : QString());
    title_->setText(qs(song.title));
    duration_->setText(song.durationSec ? formatDuration(*song.durationSec) : QString());
    starred_ = song.starred;
    rating_ = song.userRating.value_or(0);
    stars_->setRating(rating_);
    restyle();
    // A reused row keeps its size, so geometryChange won't fit the new title and time: fit them here.
    layout();
}

void RunTrack::setPlaying(bool playing) {
    if (playing == playing_) return;
    playing_ = playing;
    highlight_->setVisible(playing);
    title_->setFont(titleFont(playing));
    number_->setVisible(!playing);
    playingMark_->setVisible(playing);
    layout();
}

void RunTrack::setStarred(bool starred) {
    starred_ = starred;
    restyle();
}

void RunTrack::setRating(int rating) {
    rating_ = rating;
    stars_->setRating(rating);
    restyle();
}

// The stars and the heart come up on hover, or stay when they have something to say.
void RunTrack::restyle() {
    heart_->setIcon(starred_ ? QStringLiteral("favorite") : QStringLiteral("favorite_border"));
    heart_->setTint(starred_ ? colors::OnBg : colors::OnBgMuted);
    heart_->setVisible(hovered() || starred_);
    stars_->setVisible(hovered() || rating_ > 0);
}

void RunTrack::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void RunTrack::layout() {
    highlight_->setSize(size());
    const double mid = height() / 2;
    auto centre = [mid](QQuickItem* item, double x, double h) { item->setPosition(QPointF(x, std::round(mid - h / 2))); };

    // From the right: the time, the heart's box, the stars' box; the title takes what is left.
    const double timeX = width() - TRACK_PAD - TIME_W;
    const double heartX = timeX - HEART_BOX;
    const double starsX = heartX - STARS_BOX;
    const double titleX = TRACK_PAD + NUMBER_W;

    centre(number_, TRACK_PAD, number_->implicitHeight());
    number_->setWidth(std::min(NUMBER_W, number_->implicitWidth()));
    centre(playingMark_, TRACK_PAD, MARK);
    centre(title_, titleX, title_->implicitHeight());
    title_->setWidth(std::min(std::max(0.0, starsX - TITLE_END - titleX), title_->implicitWidth()));
    centre(stars_, starsX, stars_->height());
    centre(heart_, heartX, HEART);
    const double timeW = std::min(TIME_W, duration_->implicitWidth());
    centre(duration_, timeX + TIME_W - timeW, duration_->implicitHeight());
    duration_->setWidth(timeW);
}

// --- AlbumRunCard ---

Album runAlbum(const Song& first, int songCount) {
    return Album{.id = first.albumId.value_or(first.id), .name = first.album.value_or(first.title), .artist = first.artist,
                 .artistId = first.artistId, .coverArt = first.coverArt, .year = first.year, .songCount = songCount};
}

AlbumRunCard::AlbumRunCard(PageEnv& env, QQuickItem* parent) : QQuickItem(parent), env_(env) {
    glass_ = new Glass(env_.ui.ambient, env_.ui.glass, GlassKind::Card, CARD_RADIUS, this);
    caseButton_ = new ContextPressable(this);
    caseButton_->setSize(QSizeF(COLUMN_W, CASE_H));
    case_ = new cd::JewelCase(env_.ui, caseButton_);
    case_->setSize(QSizeF(COLUMN_W, CASE_H));
    title_ = new ClampedText(type::section(), colors::OnBg, TEXT_LINES, 0, this);
    detail_ = new ClampedText(type::detail(), colors::OnBgMuted, TEXT_LINES, 0, this);
    title_->setWidth(COLUMN_W);
    detail_->setWidth(COLUMN_W);
    connect(caseButton_, &Pressable::clicked, this, &AlbumRunCard::playRun);
    connect(caseButton_, &ContextPressable::contextRequested, this, [this](QPointF at) {
        ContextMenu::open(env_.ui, caseButton_, at, menus::forAlbum(env_, album_, caseButton_));
    });
}

double AlbumRunCard::heightFor(const Song& first, int songCount) {
    const double column = CASE_H + TITLE_GAP + textHeight(runTitle(first), type::section(), TEXT_LINES) +
                          textHeight(runDetail(first), type::detail(), TEXT_LINES);
    const double tracks = songCount * RunTrack::HEIGHT + std::max(0, songCount - 1) * TRACK_GAP;
    return CARD_PAD + std::max(column, tracks) + CARD_PAD;
}

RunTrack* AlbumRunCard::track(size_t i) {
    while (tracks_.size() <= i) {
        auto* row = new RunTrack(env_.ui, this);
        // The row is reused for other songs: everything reads its song at the time.
        connect(row, &Pressable::clicked, this, [this, row] { emit playFrom(row->property("index").toInt()); });
        connect(row, &ContextPressable::contextRequested, this, [this, row](QPointF at) {
            ContextMenu::open(env_.ui, row, at, menus::forSong(env_, row->song(), row));
        });
        connect(row, &RunTrack::starToggled, row, [this, row](bool on) {
            env_.library.setStarred(StarTargets{.songIds = {row->song().id}}, on);
        });
        connect(row, &RunTrack::rated, row, [this, row](int rating) { env_.library.rateSong(row->song().id, rating); });
        connect(&env_.library, &LibraryData::marksChanged, row, [this, row](const QString& id) {
            if (id.toStdString() != row->song().id) return;
            row->setStarred(env_.library.isStarred(row->song().id, row->song().starred));
            row->setRating(env_.library.ratingOf(row->song().id, row->song().userRating));
        });
        tracks_.push_back(row);
    }
    return tracks_[i];
}

void AlbumRunCard::setRun(const std::vector<Song>& ordered, SongsRun run, const std::string& playingId) {
    run_ = run;
    const Song& first = ordered[static_cast<size_t>(run.start)];
    album_ = runAlbum(first, run.size);
    caseButton_->setObjectName(QStringLiteral("run:") + qs(album_.id));
    case_->setAlbum(album_);
    title_->setText(runTitle(first));
    detail_->setText(runDetail(first));
    for (int i = 0; i < run.size; ++i) {
        const Song& song = ordered[static_cast<size_t>(run.start + i)];
        RunTrack* row = track(static_cast<size_t>(i));
        row->setVisible(true);
        row->setObjectName(QStringLiteral("song:") + qs(song.id));
        row->setProperty("index", run.start + i);
        row->setSong(song);
        row->setStarred(env_.library.isStarred(song.id, song.starred));
        row->setRating(env_.library.ratingOf(song.id, song.userRating));
        row->setPlaying(!playingId.empty() && song.id == playingId);
    }
    for (size_t i = static_cast<size_t>(run.size); i < tracks_.size(); ++i) tracks_[i]->setVisible(false);
    layout();
}

std::vector<RunTrack*> AlbumRunCard::tracks() const {
    return {tracks_.begin(), tracks_.begin() + std::min(tracks_.size(), static_cast<size_t>(run_.size))};
}

void AlbumRunCard::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void AlbumRunCard::layout() {
    glass_->setSize(size());
    caseButton_->setPosition(QPointF(CARD_PAD, CARD_PAD));
    // The title and detail each take at least a line, as a the old UI toolkit Text does even when empty.
    const double titleY = CARD_PAD + CASE_H + TITLE_GAP;
    title_->setPosition(QPointF(CARD_PAD, titleY));
    detail_->setPosition(QPointF(CARD_PAD, titleY + std::max(title_->implicitHeight(), lineHeight(type::section()))));

    const double x = CARD_PAD + COLUMN_W + COLUMN_GAP;
    const double w = std::max(0.0, width() - CARD_PAD - x);
    double y = CARD_PAD;
    for (RunTrack* row : tracks()) {
        row->setPosition(QPointF(x, y));
        row->setSize(QSizeF(w, RunTrack::HEIGHT));
        y += RunTrack::HEIGHT + TRACK_GAP;
    }
}

}  // namespace apollo::ui
