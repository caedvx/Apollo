// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/collection_song_tile.hpp"

#include <QFontMetricsF>
#include <QStringList>
#include <algorithm>
#include <cmath>

#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// CollectionPages SongTile: 22 px corners, 12 px in at both sides, a 52 px cover with 8 px corners, 12 px between
// it and the text, the "N · time" line 2 px below the others, a 30 px heart.
constexpr double RADIUS = 22;
constexpr double PAD_X = 12;
constexpr double COVER = 52;
constexpr double COVER_RADIUS = 8;
constexpr double TEXT_GAP = 12;
constexpr double FACTS_TOP = 2;
constexpr double HEART = 30;
// The playing tile's light and mark, as a playing SongRow's.
constexpr double PLAYING_ALPHA = 0.08;
constexpr double MARK = 12;
constexpr double MARK_GAP = 4;

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

QFont titleFont(bool playing) {
    QFont font = type::body();
    if (playing) font.setWeight(QFont::DemiBold);
    return font;
}

}  // namespace

SongTile::SongTile(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
    glass_ = new Glass(ui.ambient, ui.glass, GlassKind::Card, RADIUS, this);
    highlight_ = new RoundedRect(this);
    highlight_->setRadius(RADIUS);
    highlight_->setColor(colors::white(PLAYING_ALPHA));
    highlight_->setVisible(false);
    hover_ = new HoverBackground(this, RADIUS);
    cover_ = new CoverImage(ui.covers, this);
    cover_->setRadius(COVER_RADIUS);
    cover_->setSize(QSizeF(COVER, COVER));
    title_ = new Text(QString(), titleFont(false), colors::OnBg, this);
    detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    playingMark_ = new Icon(QStringLiteral("equalizer"), colors::OnBg, MARK, this);
    playingMark_->setVisible(false);
    facts_ = new Text(QString(), type::num(), colors::OnBgMuted, this);
    heart_ = new IconButton(ui, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), this, HEART,
                            HEART * 0.55);
    connect(heart_, &Pressable::clicked, this, [this] {
        setStarred(!starred_);
        emit starToggled(starred_);
    });
    connect(this, &Pressable::hoveredChanged, this, &SongTile::restyle);
    restyle();
}

void SongTile::setSong(const Song& song, int number) {
    song_ = song;
    cover_->setCover(song.coverArt ? QString::fromStdString(*song.coverArt) : QString());
    title_->setText(QString::fromStdString(song.title));
    QStringList parts;
    if (song.artist) parts << QString::fromStdString(*song.artist);
    if (song.album) parts << QString::fromStdString(*song.album);
    detail_->setText(parts.join(QStringLiteral(" · ")));
    const QString time = song.durationSec ? formatDuration(*song.durationSec) : QString();
    facts_->setText(QStringLiteral("%1 · %2").arg(number).arg(time));
    starred_ = song.starred;
    restyle();
}

void SongTile::setPlaying(bool playing) {
    if (playing == playing_) return;
    playing_ = playing;
    highlight_->setVisible(playing);
    title_->setFont(titleFont(playing));
    playingMark_->setVisible(playing);
    layout();
}

void SongTile::setStarred(bool starred) {
    starred_ = starred;
    restyle();
}

double SongTile::heightFor(double /*width*/) { return HEIGHT; }

// The heart comes up on hover, or stays when the song is a favourite.
void SongTile::restyle() {
    heart_->setIcon(starred_ ? QStringLiteral("favorite") : QStringLiteral("favorite_border"));
    heart_->setTint(starred_ ? colors::OnBg : colors::OnBgMuted);
    heart_->setVisible(hovered() || starred_);
    layout();
}

void SongTile::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void SongTile::layout() {
    for (QQuickItem* fill : {static_cast<QQuickItem*>(glass_), static_cast<QQuickItem*>(highlight_),
                             static_cast<QQuickItem*>(hover_)}) {
        fill->setPosition(QPointF(0, 0));
        fill->setSize(size());
    }
    const double mid = height() / 2;
    cover_->setPosition(QPointF(PAD_X, std::round(mid - COVER / 2)));

    // A Row: the heart takes room only while it shows; the text column gets the rest (Modifier.weight(1f)).
    double right = width() - PAD_X;
    if (heart_->isVisible()) {
        right -= HEART;
        heart_->setPosition(QPointF(right, std::round(mid - HEART / 2)));
    }
    const double x = PAD_X + COVER + TEXT_GAP;
    const double columnW = std::max(0.0, right - x);

    const double titleH = lineHeight(titleFont(playing_));
    const double detailH = lineHeight(type::detail());
    const double factsH = lineHeight(type::num());
    double y = std::round(mid - (titleH + detailH + FACTS_TOP + factsH) / 2);
    title_->setPosition(QPointF(x, y));
    title_->setWidth(std::min(columnW, title_->implicitWidth()));
    y += titleH;
    detail_->setPosition(QPointF(x, y));
    detail_->setWidth(std::min(columnW, detail_->implicitWidth()));
    y += detailH + FACTS_TOP;

    double factsX = x;
    if (playingMark_->isVisible()) {
        playingMark_->setPosition(QPointF(x, std::round(y + (factsH - MARK) / 2)));
        factsX += MARK + MARK_GAP;
    }
    facts_->setPosition(QPointF(factsX, y));
    facts_->setWidth(std::min(std::max(0.0, x + columnW - factsX), facts_->implicitWidth()));
}

void showMarks(PageEnv& env, SongTile* tile) {
    tile->setStarred(env.library.isStarred(tile->song().id, tile->song().starred));
}

void followMarks(PageEnv& env, SongTile* tile) {
    QObject::connect(tile, &SongTile::starToggled, tile, [&env, tile](bool on) {
        env.library.setStarred(StarTargets{.songIds = {tile->song().id}}, on);
    });
    QObject::connect(&env.library, &LibraryData::marksChanged, tile, [&env, tile](const QString& id) {
        if (id.toStdString() == tile->song().id) showMarks(env, tile);
    });
}

}  // namespace apollo::ui
