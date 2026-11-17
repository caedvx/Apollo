// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/library/widgets.hpp"

#include <QFontMetricsF>
#include <QMouseEvent>
#include <QQuickWindow>
#include <algorithm>
#include <array>
#include <cmath>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

QString qs(const std::optional<std::string>& s) { return s ? QString::fromStdString(*s) : QString(); }

QFont weighted(QFont font, QFont::Weight weight) {
    font.setWeight(weight);
    return font;
}

// Cover: rounded 6 dp on Surface3; art crossfades in over 220 ms (FADE_IN_AFTER is the house step nearest it).
constexpr double COVER_RADIUS = 6;

// Library AlbumTile.
constexpr double TILE_TEXT_GAP = 8;
constexpr double TILE_LIFT = 4;
constexpr double PLAY_SIZE = 40;
constexpr double PLAY_ICON = 22;
constexpr double PLAY_INSET = 10;

// LibraryWidgets SongRow.
constexpr double ROW_GAP = 1;
constexpr double ROW_PAD_X = 12;
constexpr double ROW_PAD_Y = 9;
constexpr double ROW_RADIUS = 12;
constexpr double NUMBER_WIDTH = 30;
constexpr double THUMB = 40;
constexpr double THUMB_RADIUS = 2;
constexpr double THUMB_GAP = 12;
constexpr double HEART = 30;
// Library SongRow: the stars sit at the start of an 80 px box before the heart.
constexpr double STARS_BOX = 80;
constexpr double DURATION_GAP = 10;
constexpr double PLAYING_ALPHA = 0.08;

// LibraryWidgets SectionTitle and PageTitle.
constexpr double SECTION_TOP = 22;
constexpr double SECTION_BOTTOM = 10;
constexpr double SECTION_TRAILING_GAP = 8;
constexpr double HEADER_TOP = 28;
constexpr double HEADER_BOTTOM = 18;
constexpr double HEADER_TITLE_SIZE = 30;
constexpr double SUBTITLE_GAP = 2;
constexpr double ACTION_GAP = 8;

QFont headerTitleFont() {
    QFont font = type::display();
    font.setPointSizeF(HEADER_TITLE_SIZE * 0.75);  // px to pt, as theme.cpp
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * HEADER_TITLE_SIZE);
    return font;
}

}  // namespace

QString formatDuration(int seconds) {
    seconds = std::max(0, seconds);
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

// --- CoverImage ---

CoverImage::CoverImage(CoverLoader& covers, QQuickItem* parent) : RoundedImage(parent), covers_(covers) {
    setRadius(COVER_RADIUS);
    setFill(colors::Surface3);
    reveal_ = new Tween(0, [this](double v) { setReveal(v); }, this);
    connect(&covers_, &CoverLoader::loaded, this, [this](const QString& coverArt) {
        if (coverArt != cover_) return;
        const QImage image = covers_.get(cover_, requested_);
        if (image.isNull()) return;
        setImage(image);
        if (reveal_->target() < 1) reveal_->to(1, motion::FADE_IN_AFTER);
    });
}

int CoverImage::requestSize(double logical, double dpr) {
    static constexpr std::array<int, 8> STEPS{64, 128, 192, 256, 384, 512, 768, 1024};
    const double wanted = logical * dpr;
    for (int step : STEPS) {
        if (step >= wanted) return step;
    }
    return STEPS.back();
}

void CoverImage::setCover(const QString& coverArt, const QString& album, const QString& artist) {
    album_ = album;
    artist_ = artist;
    if (coverArt == cover_ && requested_ > 0) return;
    cover_ = coverArt;
    requested_ = 0;
    fetch();
}

void CoverImage::fetch() {
    const double side = std::max(width(), height());
    if (side <= 0) return;
    const double dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const int size = requestSize(side, dpr);
    // A smaller box keeps the sharper copy it has.
    if (size <= requested_) return;
    const bool first = requested_ == 0;
    requested_ = size;
    if (size >= CoverLoader::HI_RES_FROM_PX && !cover_.isEmpty() && !album_.isEmpty()) {
        covers_.describe(cover_, album_, artist_);
    }
    const QImage image = cover_.isEmpty() ? QImage() : covers_.get(cover_, size);
    if (!image.isNull()) {
        setImage(image);
        if (first) reveal_->jump(1);
    } else if (first) {
        // Not in memory yet: the placeholder until loaded() brings it.
        setImage(QImage());
        reveal_->jump(0);
    }
}

void CoverImage::geometryChange(const QRectF& next, const QRectF& previous) {
    RoundedImage::geometryChange(next, previous);
    if (next.size() != previous.size()) fetch();
}

void CoverImage::itemChange(ItemChange change, const ItemChangeData& data) {
    RoundedImage::itemChange(change, data);
    if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged) fetch();
}

// --- ContextPressable ---

ContextPressable::ContextPressable(QQuickItem* parent) : Pressable(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
}

void ContextPressable::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::RightButton) {
        emit contextRequested(event->scenePosition());
        event->accept();
        return;
    }
    Pressable::mousePressEvent(event);
}

void ContextPressable::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::RightButton) return;
    Pressable::mouseReleaseEvent(event);
}

// --- AlbumTile ---

AlbumTile::AlbumTile(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
    lift_ = new QQuickItem(this);
    cover_ = new CoverImage(ui.covers, lift_);

    play_ = new Pressable(lift_);
    auto* disc = new RoundedRect(play_);
    disc->setColor(colors::OnBg);
    disc->setRadius(PLAY_SIZE / 2);
    disc->setSize(QSizeF(PLAY_SIZE, PLAY_SIZE));
    auto* icon = new Icon(QStringLiteral("play_arrow"), colors::Bg, PLAY_ICON, play_);
    icon->setPosition(QPointF((PLAY_SIZE - PLAY_ICON) / 2, (PLAY_SIZE - PLAY_ICON) / 2));
    play_->setSize(QSizeF(PLAY_SIZE, PLAY_SIZE));
    play_->setOpacity(0);
    play_->setVisible(false);
    connect(play_, &Pressable::clicked, this, &AlbumTile::playClicked);

    title_ = new Text(QString(), type::body(), colors::OnBg, this);
    detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);

    liftTween_ = new Tween(0, [this](double v) { lift_->setY(-TILE_LIFT * v); }, this);
    // The play button fades in quickly and rises from half its height (Library Reveal).
    playShown_ = new Tween(0, [this](double v) {
        play_->setOpacity(v);
        play_->setVisible(v > 0);
        layout();
    }, this);
    connect(this, &Pressable::hoveredChanged, this, [this](bool hovered) {
        liftTween_->to(hovered ? 1 : 0, motion::MOVE);
        playShown_->to(hovered && playable_ ? 1 : 0, hovered ? motion::MOVE : motion::QUICK);
    });
}

void AlbumTile::setAlbum(const Album& album) {
    album_ = album;
    cover_->setCover(qs(album.coverArt), QString::fromStdString(album.name), qs(album.artist));
    title_->setText(QString::fromStdString(album.name));
    QStringList parts;
    if (album.artist) parts << QString::fromStdString(*album.artist);
    if (album.year) parts << QString::number(*album.year);
    detail_->setText(parts.join(QStringLiteral(" · ")));
}

void AlbumTile::setPlayable(bool playable) {
    playable_ = playable;
    if (!playable) playShown_->jump(0);
}

double AlbumTile::heightFor(double width) {
    return width + TILE_TEXT_GAP + lineHeight(type::body()) + lineHeight(type::detail());
}

void AlbumTile::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void AlbumTile::layout() {
    const double side = width();
    lift_->setSize(QSizeF(side, side));
    cover_->setSize(QSizeF(side, side));
    const double rise = (1 - playShown_->value()) * PLAY_SIZE / 2;
    play_->setPosition(QPointF(side - PLAY_INSET - PLAY_SIZE, side - PLAY_INSET - PLAY_SIZE + rise));
    title_->setPosition(QPointF(0, side + TILE_TEXT_GAP));
    title_->setWidth(side);
    detail_->setPosition(QPointF(0, side + TILE_TEXT_GAP + lineHeight(type::body())));
    detail_->setWidth(side);
}

// --- SongRow ---

SongRow::SongRow(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
    highlight_ = new RoundedRect(this);
    highlight_->setRadius(ROW_RADIUS);
    highlight_->setColor(colors::white(PLAYING_ALPHA));
    highlight_->setVisible(false);
    hover_ = new HoverBackground(this, ROW_RADIUS);
    number_ = new Text(QString(), type::num(), colors::OnBgMuted, this);
    playingMark_ = new Icon(QStringLiteral("equalizer"), colors::OnBg, 16, this);
    playingMark_->setVisible(false);
    cover_ = new CoverImage(ui.covers, this);
    cover_->setRadius(THUMB_RADIUS);
    cover_->setSize(QSizeF(THUMB, THUMB));
    cover_->setVisible(false);
    title_ = new Text(QString(), type::body(), colors::OnBg, this);
    detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    heart_ = new IconButton(ui, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), this, HEART, HEART * 0.55);
    connect(heart_, &Pressable::clicked, this, [this] {
        setStarred(!starred_);
        emit starToggled(starred_);
    });
    stars_ = new player::RatingStars(this);
    connect(stars_, &player::RatingStars::rated, this, [this](int rating) {
        setRating(rating);
        emit rated(rating);
    });
    connect(this, &Pressable::hoveredChanged, this, &SongRow::restyleHeart);
    duration_ = new Text(QString(), type::num(), colors::OnBgMuted, this);
    restyleHeart();
}

void SongRow::setSong(const Song& song, int number) {
    song_ = song;
    number_->setText(QString::number(number));
    title_->setText(QString::fromStdString(song.title));
    if (showAlbum_) {
        QStringList parts;
        if (song.artist && !song.artist->empty()) parts << QString::fromStdString(*song.artist);
        if (song.album && !song.album->empty()) parts << QString::fromStdString(*song.album);
        detail_->setText(parts.join(QStringLiteral(" · ")));
        cover_->setCover(qs(song.coverArt));
    } else {
        detail_->setText(qs(song.artist));
    }
    duration_->setText(song.durationSec ? formatDuration(*song.durationSec) : QString());
    setStarred(song.starred);
    setRating(song.userRating.value_or(0));
    layout();
}

void SongRow::setShowAlbum(bool show) {
    if (show == showAlbum_) return;
    showAlbum_ = show;
    cover_->setVisible(show);
    setSong(song_, number_->text().toInt());
}

void SongRow::setPlaying(bool playing) {
    if (playing == playing_) return;
    playing_ = playing;
    highlight_->setVisible(playing);
    title_->setFont(weighted(type::body(), playing ? QFont::DemiBold : QFont::Medium));
    number_->setVisible(!playing);
    playingMark_->setVisible(playing);
}

void SongRow::setStarred(bool starred) {
    starred_ = starred;
    restyleHeart();
}

void SongRow::setRating(int rating) {
    rating_ = rating;
    stars_->setRating(rating);
    restyleHeart();
}

void SongRow::setRatable(bool ratable) {
    if (ratable == ratable_) return;
    ratable_ = ratable;
    restyleHeart();
    layout();
}

// The heart and the stars show on hover, or when they have something to say.
void SongRow::restyleHeart() {
    heart_->setIcon(starred_ ? QStringLiteral("favorite") : QStringLiteral("favorite_border"));
    heart_->setTint(starred_ ? colors::OnBg : colors::OnBgMuted);
    heart_->setVisible(starred_ || hovered());
    stars_->setVisible(ratable_ && (rating_ > 0 || hovered()));
}

double SongRow::heightFor(bool showAlbum) {
    const double text = lineHeight(type::body()) + lineHeight(type::detail());
    const double content = std::max({text, HEART, showAlbum ? THUMB : 0.0});
    return ROW_GAP * 2 + ROW_PAD_Y * 2 + std::ceil(content);
}

void SongRow::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void SongRow::layout() {
    // The visible pill sits 1 px inside the row, so rows read as separate pills.
    const QRectF pill(0, ROW_GAP, width(), std::max(0.0, height() - ROW_GAP * 2));
    highlight_->setPosition(pill.topLeft());
    highlight_->setSize(pill.size());
    hover_->setPosition(pill.topLeft());
    hover_->setSize(pill.size());
    const double mid = pill.center().y();

    double x = ROW_PAD_X;
    number_->setPosition(QPointF(x, mid - number_->implicitHeight() / 2));
    playingMark_->setPosition(QPointF(x, mid - 8));
    x += NUMBER_WIDTH;
    if (showAlbum_) {
        cover_->setPosition(QPointF(x, mid - THUMB / 2));
        x += THUMB + THUMB_GAP;
    }

    double right = width() - ROW_PAD_X;
    const double durationW = duration_->text().isEmpty() ? 0 : duration_->implicitWidth();
    duration_->setPosition(QPointF(right - durationW, mid - duration_->implicitHeight() / 2));
    if (durationW > 0) right -= durationW + DURATION_GAP;
    heart_->setPosition(QPointF(right - HEART, mid - HEART / 2));
    right -= HEART;
    if (ratable_) {
        right -= STARS_BOX;
        stars_->setPosition(QPointF(right, std::round(mid - stars_->height() / 2)));
    } else {
        right -= ROW_PAD_X / 2;
    }

    const double textW = std::max(0.0, right - x);
    const double textH = title_->implicitHeight() + (detail_->text().isEmpty() ? 0 : detail_->implicitHeight());
    title_->setPosition(QPointF(x, mid - textH / 2));
    title_->setWidth(textW);
    detail_->setPosition(QPointF(x, mid - textH / 2 + title_->implicitHeight()));
    detail_->setWidth(textW);
}

// --- SectionTitle ---

SectionTitle::SectionTitle(const QString& title, const QString& trailing, QQuickItem* parent) : QQuickItem(parent) {
    title_ = new Text(title, type::section(), colors::OnBg, this);
    trailing_ = new Text(trailing, type::detail(), colors::OnBgMuted, this);
    layout();
}

void SectionTitle::setTitle(const QString& title) {
    title_->setText(title);
    layout();
}

void SectionTitle::setTrailing(const QString& trailing) {
    trailing_->setText(trailing);
    layout();
}

void SectionTitle::layout() {
    title_->setPosition(QPointF(0, SECTION_TOP));
    // Bottom-aligned with the title, as Row(verticalAlignment = Bottom).
    const double bottom = SECTION_TOP + title_->implicitHeight();
    trailing_->setVisible(!trailing_->text().isEmpty());
    trailing_->setPosition(QPointF(title_->implicitWidth() + SECTION_TRAILING_GAP, bottom - trailing_->implicitHeight()));
    const double width = title_->implicitWidth() + (trailing_->isVisible() ? SECTION_TRAILING_GAP + trailing_->implicitWidth() : 0);
    setImplicitSize(width, bottom + SECTION_BOTTOM);
}

// --- PageHeader ---

PageHeader::PageHeader(UiContext& ui, const QString& title, const QString& subtitle, QQuickItem* parent)
    : QQuickItem(parent), ui_(ui) {
    title_ = new Text(title, headerTitleFont(), colors::OnBg, this);
    subtitle_ = new Text(subtitle, type::detail(), colors::OnBgMuted, this);
    actions_ = new QQuickItem(this);
    layout();
}

void PageHeader::setTitle(const QString& title) {
    title_->setText(title);
    layout();
}

void PageHeader::setSubtitle(const QString& subtitle) {
    subtitle_->setText(subtitle);
    layout();
}

PillButton* PageHeader::addAction(const QString& text, const QString& icon, bool primary) {
    auto* button = new PillButton(ui_, text, primary, icon, actions_);
    layout();
    return button;
}

IconButton* PageHeader::addIconAction(const QString& icon, const QString& description) {
    auto* button = new IconButton(ui_, icon, description, actions_);
    layout();
    return button;
}

void PageHeader::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) layout();
}

void PageHeader::layout() {
    // Actions first: the title gets what they leave.
    double actionsW = 0;
    double actionsH = 0;
    for (QQuickItem* button : actions_->childItems()) {
        button->setPosition(QPointF(actionsW, 0));
        actionsW += button->implicitWidth() + ACTION_GAP;
        actionsH = std::max(actionsH, button->implicitHeight());
    }
    actionsW = std::max(0.0, actionsW - ACTION_GAP);
    // Buttons of different heights share a bottom line.
    for (QQuickItem* button : actions_->childItems()) button->setY(actionsH - button->implicitHeight());

    const bool hasSubtitle = !subtitle_->text().isEmpty();
    subtitle_->setVisible(hasSubtitle);
    const double textH = title_->implicitHeight() + (hasSubtitle ? SUBTITLE_GAP + subtitle_->implicitHeight() : 0);
    const double rowH = std::max(textH, actionsH);
    const double textW = std::max(0.0, width() - actionsW - (actionsW > 0 ? ACTION_GAP * 2 : 0));

    title_->setPosition(QPointF(0, HEADER_TOP + rowH - textH));
    title_->setWidth(textW);
    subtitle_->setPosition(QPointF(0, HEADER_TOP + rowH - subtitle_->implicitHeight()));
    subtitle_->setWidth(textW);
    actions_->setPosition(QPointF(width() - actionsW, HEADER_TOP + rowH - actionsH));
    actions_->setSize(QSizeF(actionsW, actionsH));
    setImplicitHeight(HEADER_TOP + rowH + HEADER_BOTTOM);
}

}  // namespace apollo::ui
