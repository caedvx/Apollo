// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/player_bar.hpp"

#include <QFile>
#include <QFontMetricsF>
#include <QTextLayout>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/player/bar_art.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/player/player_text.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Sizes from player/Player, in logical pixels.
constexpr double PADDING = 16;
constexpr double ROW_PAD = 6;           // inside the hover area round art and text
constexpr double ART_GAP = 12;
constexpr double EMPTY_ART = 54;
constexpr double TEXT_MAX = 260;
constexpr double HEART = 30;
constexpr double MIDDLE_MAX = 560;
constexpr double TRANSPORT_BUTTON = 36;
constexpr double PLAY = 44;
constexpr double PLAY_BOX = PLAY + 2;   // PlayButton keeps room to grow 2 px on hover
constexpr double TRANSPORT_GAP = 10;
constexpr double SLIDER_H = 16;
constexpr double TIME_W = 40;
constexpr double RIGHT_GAP = 8;
constexpr double MUTE = 32;
constexpr double VOLUME_W = 72;
constexpr double TOOL = 36;
// Row weights: art and title, transport, tools.
constexpr double LEFT_WEIGHT = 1;
constexpr double MIDDLE_WEIGHT = 1;
constexpr double RIGHT_WEIGHT = 1.3;
constexpr int COVER_PX = 600;

QFont titleFont() {
    QFont f = type::body();
    f.setWeight(QFont::DemiBold);
    return f;
}

QString qs(const std::string& s) { return QString::fromStdString(s); }

/// Splits `text` into the part that fits on a first line of `width` and the rest (the old UI toolkit's maxLines = 2; the
/// second line elides itself).
std::pair<QString, QString> twoLines(const QString& text, const QFont& font, double width) {
    QTextLayout layout(text, font);
    layout.beginLayout();
    QTextLine first = layout.createLine();
    first.setLineWidth(width);
    layout.endLayout();
    const int cut = first.textLength();
    return {text.left(cut).trimmed(), text.mid(cut).trimmed()};
}

void place(QQuickItem* item, double x, double y, double w, double h) {
    item->setPosition(QPointF(std::round(x), std::round(y)));
    item->setSize(QSizeF(w, h));
}

/// Text sits at its own height, centred on `centreY`.
void placeText(Text* text, double x, double centreY, double width = 0) {
    text->setPosition(QPointF(std::round(x), std::round(centreY - text->implicitHeight() / 2)));
    text->setSize(QSizeF(width, text->implicitHeight()));
}

QString volumeIconFor(int volume) {
    // app/icons has no volume_down yet; until it does the loud icon stands in.
    QString name = player::volumeIcon(volume);
    if (!QFile::exists(QStringLiteral(":/icons/%1.svg").arg(name))) name = QStringLiteral("volume_up");
    return name;
}

}  // namespace

PlayerBar::PlayerBar(UiContext& ui, services::PlayerActions& player, QQuickItem* parent)
    : QQuickItem(parent), ui_(ui), player_(player) {
    setImplicitHeight(metrics::PLAYER_BAR);

    // Left: art and title (opens Now Playing), heart, stars.
    nowPlaying_ = new player::HoverArea(this);
    emptyArt_ = new RoundedRect(nowPlaying_);
    emptyArt_->setColor(colors::Surface3);
    emptyArt_->setRadius(7);
    art_ = new player::BarArt(nowPlaying_);
    title_ = new Text(QString(), titleFont(), colors::OnBg, nowPlaying_);
    artist_ = new Text(QString(), type::detail(), colors::OnBgMuted, nowPlaying_);
    heart_ = new IconButton(ui, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), this, HEART,
                            HEART * 0.55);
    stars_ = new player::RatingStars(this);

    // Middle: transport over the seek bar.
    previous_ = new IconButton(ui, QStringLiteral("skip_previous"), QStringLiteral("Previous"), this, TRANSPORT_BUTTON, 22);
    play_ = new PlayButton(ui, PLAY, this);
    next_ = new IconButton(ui, QStringLiteral("skip_next"), QStringLiteral("Next"), this, TRANSPORT_BUTTON, 22);
    elapsed_ = new Text(QString(), type::num(), colors::OnBgMuted, this);
    seek_ = new ThinSlider(ui, this);
    total_ = new Text(QString(), type::num(), colors::OnBgMuted, this);

    // Right: audio path or error, volume, lyrics, queue, Mix this.
    badge_ = new Text(QString(), type::label(), colors::OnBgMuted, this);
    for (Text*& line : error_) line = new Text(QString(), type::detail(), colors::Error, this);
    mute_ = new IconButton(ui, QStringLiteral("volume_up"), QStringLiteral("Mute"), this, MUTE, 18);
    mute_->setTint(colors::OnBgMuted);
    volume_ = new ThinSlider(ui, this);
    lyrics_ = new IconButton(ui, QStringLiteral("lyrics"), QStringLiteral("Lyrics"), this);
    queue_ = new IconButton(ui, QStringLiteral("queue_music"), QStringLiteral("Show queue"), this);
    mix_ = new player::MixOrb(this);

    ticker_ = new player::FrameTicker([this](std::int64_t dt) {
        clock_.advance(dt);
        showPosition();
    }, this);

    connect(nowPlaying_, &Pressable::clicked, this, &PlayerBar::openNowPlaying);
    connect(heart_, &Pressable::clicked, this, [this] {
        if (songId_.empty()) return;
        const bool now = !starred_[songId_];
        starred_[songId_] = now;
        heart_->setIcon(now ? QStringLiteral("favorite") : QStringLiteral("favorite_border"));
        heart_->setTint(now ? colors::OnBg : colors::OnBgMuted);
        emit starToggled(now);
    });
    connect(stars_, &player::RatingStars::rated, this, [this](int stars) {
        if (songId_.empty()) return;
        ratings_[songId_] = stars;
        stars_->setRating(stars);
        emit rated(stars);
    });
    connect(previous_, &Pressable::clicked, &player_, [this] { player_.previous(); });
    connect(play_, &Pressable::clicked, &player_, [this] { player_.toggle(); });
    connect(next_, &Pressable::clicked, &player_, [this] { player_.next(); });
    connect(seek_, &ThinSlider::moved, this, [this](double v) {
        dragging_ = v;
        showPosition();
    });
    connect(seek_, &ThinSlider::committed, this, [this](double v) {
        player_.seek(player::seekMs(v, state_.durationMs));
        dragging_.reset();
        showPosition();
    });
    connect(mute_, &Pressable::clicked, this, [this] {
        if (state_.volume > 0) beforeMute_ = state_.volume;
        player_.setVolume(player::muteTarget(state_.volume, beforeMute_));
    });
    auto setVolume = [this](double v) { player_.setVolume(static_cast<int>(std::lround(v * 100))); };
    connect(volume_, &ThinSlider::moved, this, setVolume);
    connect(volume_, &ThinSlider::committed, this, setVolume);
    connect(lyrics_, &Pressable::clicked, this, &PlayerBar::openLyrics);
    connect(queue_, &Pressable::clicked, this, &PlayerBar::toggleQueue);
    connect(mix_, &Pressable::clicked, &player_, [this] { player_.mixFromCurrent(); });

    connect(&player_, &services::PlayerActions::stateChanged, this, &PlayerBar::onState);
    connect(&ui_.covers, &CoverLoader::loaded, this, [this](const QString& id) {
        if (coverArt_ && qs(*coverArt_) == id) showCover();
    });
    onState();
}

void PlayerBar::setCompact(bool compact) {
    if (compact_ == compact) return;
    compact_ = compact;
    onState();
}

void PlayerBar::setQueueOpen(bool open) {
    queueOpen_ = open;
    queue_->setSelected(open);
}

void PlayerBar::setArtVisible(bool visible) {
    if (artVisible_ == visible) return;
    artVisible_ = visible;
    art_->setShown(visible, true);
}

void PlayerBar::onState() {
    state_ = player_.state();
    const auto* song = state_.current();
    const std::string id = song ? song->id : std::string();
    const bool newSong = id != songId_;
    songId_ = id;

    title_->setText(song ? qs(song->title) : QStringLiteral("Nothing playing"));
    // As in the old app, a song without an artist falls back to the empty-bar hint too.
    artist_->setText(song && song->artist ? qs(*song->artist) : QStringLiteral("Pick an album or start a mix"));
    nowPlaying_->setEnabled(song != nullptr);
    emptyArt_->setVisible(song == nullptr);
    art_->setVisible(song != nullptr);
    art_->setPlaying(song && state_.playing);
    if (newSong) {
        coverArt_ = song ? song->coverArt : std::nullopt;
        // Its album is known here, so a better cover can be looked for while it plays (Now Playing shows it large).
        if (song && song->coverArt && song->album) {
            ui_.covers.describe(qs(*song->coverArt), qs(*song->album), song->artist ? qs(*song->artist) : QString());
        }
        showCover();
    }

    heart_->setVisible(song != nullptr);
    stars_->setVisible(song != nullptr && !compact_);
    showMarks();

    play_->setPlaying(state_.playing);
    total_->setText(player::formatTime(state_.durationMs));
    clock_.report(state_.positionMs, state_.playing);
    if (state_.playing) ticker_->run();
    else ticker_->stop();
    showPosition();

    const auto label = player::audioPathLabel(state_.path, state_.volume);
    badge_->setText(label.value_or(QString()));
    mute_->setIcon(volumeIconFor(state_.volume));
    volume_->setValue(state_.volume / 100.0);
    mix_->setVisible(song != nullptr);
    polish();
}

void PlayerBar::setLibrary(LibraryData* library) {
    if (library_) disconnect(library_, nullptr, this, nullptr);
    library_ = library;
    if (library_) {
        connect(library_, &LibraryData::marksChanged, this, [this](const QString& id) {
            if (id.toStdString() == songId_) showMarks();
        });
    }
    showMarks();
}

void PlayerBar::showMarks() {
    const Song* song = state_.current();
    if (!song) return;
    const auto star = starred_.find(song->id);
    bool starred = star != starred_.end() ? star->second : song->starred;
    const auto rating = ratings_.find(song->id);
    int stars = rating != ratings_.end() ? rating->second : song->userRating.value_or(0);
    // The library's word wins: a row may have changed them since.
    if (library_) {
        starred = library_->isStarred(song->id, starred);
        stars = library_->ratingOf(song->id, stars);
    }
    starred_[song->id] = starred;
    heart_->setIcon(starred ? QStringLiteral("favorite") : QStringLiteral("favorite_border"));
    heart_->setTint(starred ? colors::OnBg : colors::OnBgMuted);
    stars_->setRating(stars);
}

void PlayerBar::showPosition() {
    const std::int64_t duration = state_.durationMs;
    std::int64_t position = std::max<std::int64_t>(clock_.position(), 0);
    if (duration > 0) position = std::min(position, duration);
    const std::int64_t shown = dragging_ ? player::seekMs(*dragging_, duration) : position;
    const QString time = player::formatTime(shown);
    if (time != elapsed_->text()) elapsed_->setText(time);
    seek_->setValue(dragging_.value_or(player::seekFraction(position, duration)));
}

void PlayerBar::showCover() {
    art_->setCover(coverArt_ ? ui_.covers.get(qs(*coverArt_), COVER_PX) : QImage());
}

void PlayerBar::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

void PlayerBar::updatePolish() {
    // A the old UI toolkit Row of three weighted parts inside 16 px padding; the middle stops growing at 560 px and the tools
    // follow straight after it.
    const double inner = std::max(0.0, width() - 2 * PADDING);
    const double share = inner / (LEFT_WEIGHT + MIDDLE_WEIGHT + RIGHT_WEIGHT);
    const double leftW = share * LEFT_WEIGHT;
    const double middleW = std::min(share * MIDDLE_WEIGHT, MIDDLE_MAX);
    const double rightW = share * RIGHT_WEIGHT;
    const double centreY = height() / 2;
    layoutLeft(PADDING, leftW, centreY);
    layoutMiddle(PADDING + leftW, middleW, height());
    layoutRight(PADDING + leftW + middleW, rightW, centreY);
}

void PlayerBar::layoutLeft(double x, double width, double centreY) {
    const bool song = !songId_.empty();
    const double artW = song ? player::BarArt::WIDTH : EMPTY_ART;
    const double artH = song ? player::BarArt::HEIGHT : EMPTY_ART;
    const double chrome = ROW_PAD + artW + ART_GAP + ROW_PAD;
    const double textW = std::clamp(std::max(title_->implicitWidth(), artist_->implicitWidth()), 0.0,
                                    std::max(0.0, std::min(TEXT_MAX, width - chrome)));
    const double rowW = chrome + textW;
    const double rowH = artH + 2 * ROW_PAD;
    place(nowPlaying_, x, centreY - rowH / 2, rowW, rowH);
    emptyArt_->setPosition(QPointF(ROW_PAD, ROW_PAD));
    emptyArt_->setSize(QSizeF(EMPTY_ART, EMPTY_ART));
    art_->setPosition(QPointF(ROW_PAD, ROW_PAD));
    const double textX = ROW_PAD + artW + ART_GAP;
    const double textH = title_->implicitHeight() + artist_->implicitHeight();
    const double textTop = rowH / 2 - textH / 2;
    title_->setPosition(QPointF(textX, std::round(textTop)));
    title_->setSize(QSizeF(textW, title_->implicitHeight()));
    artist_->setPosition(QPointF(textX, std::round(textTop + title_->implicitHeight())));
    artist_->setSize(QSizeF(textW, artist_->implicitHeight()));

    // Heart and stars take what the title leaves. As in a the old UI toolkit Row the heart narrows when short of room (its icon
    // stays centred); it goes once its icon no longer fits. The stars show only when all five fit.
    if (song) {
        const double end = x + width;
        const double heartX = x + rowW + 4;
        const double heartW = std::clamp(end - heartX, 0.0, HEART);
        heart_->setVisible(heartW >= HEART * 0.55);
        place(heart_, heartX, centreY - HEART / 2, heartW, HEART);
        const double starsX = heartX + heartW + 2;
        stars_->setVisible(!compact_ && starsX + stars_->width() <= end);
        stars_->setPosition(QPointF(std::round(starsX), std::round(centreY - stars_->height() / 2)));
    }
}

void PlayerBar::layoutMiddle(double x, double width, double height) {
    const double columnH = PLAY_BOX + SLIDER_H;
    const double top = (height - columnH) / 2;
    const double transportW = TRANSPORT_BUTTON + TRANSPORT_GAP + PLAY_BOX + TRANSPORT_GAP + TRANSPORT_BUTTON;
    const double tx = x + (width - transportW) / 2;
    const double buttonY = top + (PLAY_BOX - TRANSPORT_BUTTON) / 2;
    place(previous_, tx, buttonY, TRANSPORT_BUTTON, TRANSPORT_BUTTON);
    place(play_, tx + TRANSPORT_BUTTON + TRANSPORT_GAP, top, PLAY_BOX, PLAY_BOX);
    place(next_, tx + TRANSPORT_BUTTON + TRANSPORT_GAP + PLAY_BOX + TRANSPORT_GAP, buttonY, TRANSPORT_BUTTON,
          TRANSPORT_BUTTON);

    const double seekY = top + PLAY_BOX;
    const double seekMid = seekY + SLIDER_H / 2;
    placeText(elapsed_, x, seekMid);
    place(seek_, x + TIME_W, seekY, std::max(0.0, width - 2 * TIME_W), SLIDER_H);
    placeText(total_, x + width - TIME_W + 8, seekMid);
}

void PlayerBar::layoutRight(double x, double width, double centreY) {
    struct Slot {
        QQuickItem* item;
        double w;
    };
    // Packed to the right edge with 8 px between; the badge or error line takes what's left, up to its own width.
    std::vector<Slot> fixed{{mute_, MUTE + VOLUME_W}, {lyrics_, TOOL}, {queue_, TOOL}};
    if (mix_->isVisible()) fixed.push_back({mix_, player::MixOrb::SIZE});
    double used = 0;
    for (const Slot& s : fixed) used += s.w;
    used += RIGHT_GAP * static_cast<double>(fixed.size() - 1);

    const bool error = state_.error.has_value();
    const bool badge = !error && !compact_ && !badge_->text().isEmpty();
    const double room = width - used - RIGHT_GAP;
    double flexW = 0;
    if (error) {
        const QString text = qs(*state_.error);
        flexW = std::min(QFontMetricsF(type::detail()).horizontalAdvance(text), room);
        auto [first, rest] = twoLines(text, type::detail(), std::max(flexW, 1.0));
        error_[0]->setText(first);
        error_[1]->setText(rest);
    } else if (badge) {
        flexW = std::min(badge_->implicitWidth(), room);
    }
    const bool flex = (error || badge) && flexW >= 1;
    badge_->setVisible(badge && flex);
    error_[0]->setVisible(error && flex);
    error_[1]->setVisible(error && flex && !error_[1]->text().isEmpty());

    double cx = x + width - used - (flex ? flexW + RIGHT_GAP : 0);
    if (badge && flex) placeText(badge_, cx, centreY, flexW);
    if (error && flex) {
        const double lineH = error_[0]->implicitHeight();
        if (error_[1]->isVisible()) {
            placeText(error_[0], cx, centreY - lineH / 2, flexW);
            placeText(error_[1], cx, centreY + lineH / 2, flexW);
        } else {
            placeText(error_[0], cx, centreY, flexW);
        }
    }
    if (flex) cx += flexW + RIGHT_GAP;

    place(mute_, cx, centreY - MUTE / 2, MUTE, MUTE);
    place(volume_, cx + MUTE, centreY - SLIDER_H / 2, VOLUME_W, SLIDER_H);
    cx += MUTE + VOLUME_W + RIGHT_GAP;
    place(lyrics_, cx, centreY - TOOL / 2, TOOL, TOOL);
    cx += TOOL + RIGHT_GAP;
    place(queue_, cx, centreY - TOOL / 2, TOOL, TOOL);
    cx += TOOL + RIGHT_GAP;
    if (mix_->isVisible()) place(mix_, cx, centreY - player::MixOrb::SIZE / 2, player::MixOrb::SIZE, player::MixOrb::SIZE);
}

}  // namespace apollo::ui
