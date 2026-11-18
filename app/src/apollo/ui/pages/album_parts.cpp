// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/album_parts.hpp"

#include <QFontMetricsF>
#include <algorithm>
#include <cmath>

#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/pages/album_tracks.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Pages TrackTile: 72 px tall, 20 px corners, 14 px in on the left and 10 px on the right; the number is
// display type at 22 px in a 34 px column; stars 8 px after the time; a 30 px heart.
constexpr double RADIUS = 20;
constexpr double PAD_START = 14;
constexpr double PAD_END = 10;
constexpr double NUMBER_SIZE = 22;
constexpr double NUMBER_WIDTH = 34;
constexpr double STARS_GAP = 8;
constexpr double HEART = 30;
constexpr int TITLE_LINES = 2;
// The playing tile's light, as a playing SongRow's.
constexpr double PLAYING_ALPHA = 0.08;
constexpr double MARK = 16;

double fontHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

QFont numberFont() {
    QFont font = type::display();
    font.setPointSizeF(NUMBER_SIZE * 0.75);  // px to pt, as theme.cpp
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * NUMBER_SIZE);
    return font;
}

QFont titleFont(bool playing) {
    QFont font = type::body();
    font.setWeight(playing ? QFont::DemiBold : QFont::Medium);
    return font;
}

}  // namespace

// --- ClampedText ---

ClampedText::ClampedText(const QFont& font, const QColor& color, int maxLines, double lineHeight, QQuickItem* parent)
    : QQuickItem(parent), font_(font), color_(color), maxLines_(maxLines), lineHeight_(lineHeight) {}

void ClampedText::setText(const QString& text) {
    if (text == text_) return;
    text_ = text;
    layout();
}

void ClampedText::setFont(const QFont& font) {
    font_ = font;
    for (Text* line : lines_) line->setFont(font);
    layout();
}

QStringList ClampedText::lines() const {
    QStringList out;
    for (const Text* line : lines_) {
        if (line->isVisible()) out << line->text();
    }
    return out;
}

double ClampedText::lineHeight() const { return lineHeight_ > 0 ? lineHeight_ : fontHeight(font_); }

void ClampedText::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) layout();
}

void ClampedText::layout() {
    const QStringList wrapped = album_tracks::wrap(text_, font_, width(), maxLines_);
    while (lines_.size() < static_cast<size_t>(wrapped.size())) lines_.push_back(new Text(QString(), font_, color_, this));
    // Each line sits in the middle of its line box, as the old UI toolkit centres a line within lineHeight.
    const double step = lineHeight();
    for (size_t i = 0; i < lines_.size(); ++i) {
        Text* line = lines_[i];
        const bool used = i < static_cast<size_t>(wrapped.size());
        line->setVisible(used);
        if (!used) continue;
        line->setText(wrapped[static_cast<qsizetype>(i)]);
        line->setWidth(width());
        line->setPosition(QPointF(0, std::round(i * step + (step - line->implicitHeight()) / 2)));
    }
    setImplicitWidth(wrapped.isEmpty() ? 0 : QFontMetricsF(font_).horizontalAdvance(text_));
    setImplicitHeight(text_.isEmpty() ? 0 : wrapped.size() * step);
}

// --- TrackTile ---

TrackTile::TrackTile(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
    glass_ = new Glass(ui.ambient, ui.glass, GlassKind::Card, RADIUS, this);
    highlight_ = new RoundedRect(this);
    highlight_->setRadius(RADIUS);
    highlight_->setColor(colors::white(PLAYING_ALPHA));
    highlight_->setVisible(false);
    hover_ = new HoverBackground(this, RADIUS);
    number_ = new Text(QString(), numberFont(), colors::OnBgMuted, this);
    playingMark_ = new Icon(QStringLiteral("equalizer"), colors::OnBg, MARK, this);
    playingMark_->setVisible(false);
    title_ = new ClampedText(titleFont(false), colors::OnBg, TITLE_LINES, 0, this);
    detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    stars_ = new player::RatingStars(this);
    heart_ = new IconButton(ui, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), this, HEART,
                            HEART * 0.55);
    connect(stars_, &player::RatingStars::rated, this, [this](int rating) {
        setRating(rating);
        emit rated(rating);
    });
    connect(heart_, &Pressable::clicked, this, [this] {
        setStarred(!starred_);
        emit starToggled(starred_);
    });
    connect(this, &Pressable::hoveredChanged, this, &TrackTile::restyle);
    connect(title_, &QQuickItem::implicitHeightChanged, this, &TrackTile::layout);
    restyle();
}

void TrackTile::setSong(const Song& song, const std::optional<std::string>& albumArtist) {
    song_ = song;
    number_->setText(song.track ? QString::number(*song.track) : QString());
    title_->setText(QString::fromStdString(song.title));
    detail_->setText(album_tracks::tileDetail(song, albumArtist));
    starred_ = song.starred;
    rating_ = song.userRating.value_or(0);
    stars_->setRating(rating_);
    restyle();
}

void TrackTile::setPlaying(bool playing) {
    if (playing == playing_) return;
    playing_ = playing;
    highlight_->setVisible(playing);
    title_->setFont(titleFont(playing));
    number_->setVisible(!playing);
    playingMark_->setVisible(playing);
}

void TrackTile::setStarred(bool starred) {
    starred_ = starred;
    restyle();
}

void TrackTile::setRating(int rating) {
    rating_ = rating;
    stars_->setRating(rating);
    restyle();
}

// The stars and the heart come up on hover, or stay when they have something to say.
void TrackTile::restyle() {
    heart_->setIcon(starred_ ? QStringLiteral("favorite") : QStringLiteral("favorite_border"));
    heart_->setTint(starred_ ? colors::OnBg : colors::OnBgMuted);
    heart_->setVisible(hovered() || starred_);
    stars_->setVisible(hovered() || rating_ > 0);
    layout();
}

void TrackTile::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void TrackTile::layout() {
    for (QQuickItem* fill : {static_cast<QQuickItem*>(glass_), static_cast<QQuickItem*>(highlight_),
                             static_cast<QQuickItem*>(hover_)}) {
        fill->setPosition(QPointF(0, 0));
        fill->setSize(size());
    }
    const double mid = height() / 2;

    number_->setPosition(QPointF(PAD_START, std::round(mid - number_->implicitHeight() / 2)));
    number_->setWidth(std::min(number_->implicitWidth(), NUMBER_WIDTH));
    playingMark_->setPosition(QPointF(PAD_START, std::round(mid - MARK / 2)));

    // A Row: the heart takes room only while it shows.
    double right = width() - PAD_END;
    if (heart_->isVisible()) {
        right -= HEART;
        heart_->setPosition(QPointF(right, std::round(mid - HEART / 2)));
    }
    const double x = PAD_START + NUMBER_WIDTH;
    const double columnW = std::max(0.0, right - x);

    title_->setWidth(columnW);
    const double detailH = fontHeight(type::detail());
    const double blockH = title_->implicitHeight() + detailH;
    const double top = std::round(mid - blockH / 2);
    title_->setPosition(QPointF(x, top));

    const double detailY = top + title_->implicitHeight();
    const double starsRoom = stars_->isVisible() ? STARS_GAP + stars_->width() : 0;
    detail_->setWidth(std::min(detail_->implicitWidth(), std::max(0.0, columnW - starsRoom)));
    detail_->setPosition(QPointF(x, detailY));
    const double starsX = x + detail_->width() + STARS_GAP;
    stars_->setPosition(QPointF(starsX, std::round(detailY + (detailH - stars_->height()) / 2)));
}

}  // namespace apollo::ui
