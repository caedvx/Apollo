// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/now_playing.hpp"

#include <QStringList>
#include <QTextLayout>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/ambient/ambient_cover.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/desktop/window_size.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/lyrics/lyrics_view.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/player/now_playing_case.hpp"
#include "apollo/ui/player/player_text.hpp"
#include "apollo/ui/player/queue_panel.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/shared_elements.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Sizes from player/Player NowPlaying and its parts, in logical pixels.
constexpr double AMBIENT_DIM = 0.6;
constexpr double AMBIENT_BLUR = 110;
constexpr double PANEL_INSET = 16;
constexpr double RADIUS = 30;
constexpr double PAD_START = 40;
constexpr double PAD_END = 24;
constexpr double PAD_TOP = 24;
constexpr double PAD_BOTTOM = 28;
constexpr double BACK = 40;
constexpr double ART_PAD = 12;
// A new album's case slides in from a tenth of the art's width to the right; the old one leaves as far to the left.
constexpr double CASE_SLIDE = 0.1;
// Expanded lyrics: the dim over the left of the window, and how far the case column drifts as it fades.
constexpr double EXPAND_DIM = 0.5;
constexpr double EXPAND_DRIFT = 48;

// Card: everything on one glass card under the art.
constexpr double CARD_MAX = 620;
constexpr double CARD_PAD_X = 26;
constexpr double CARD_PAD_Y = 22;
constexpr double TITLE_SIZE = 26;
// Spread: the same, open on the art, in one compact block.
constexpr double SPREAD_MAX = 640;
constexpr double SPREAD_TITLE_SIZE = 34;
constexpr double SPREAD_TITLE_LINE = 38;
constexpr double SPREAD_SEEK_ABOVE = 14;
constexpr double SPREAD_CONTROLS_ABOVE = 4;
constexpr double SPREAD_VOLUME_GAP = 18;
constexpr double SPREAD_BADGE_ABOVE = 6;

constexpr double HEART = 30;
constexpr double TITLE_GAP = 12;  // between the title and the heart
constexpr double SEEK_ABOVE = 16;
constexpr double SLIDER_H = 16;
constexpr double TIME_W = 40;
constexpr double CONTROLS_ABOVE = 6;
constexpr double BUTTON = 44;
constexpr double BUTTON_ICON = 28;
constexpr double PLAY = 60;
constexpr double PLAY_BOX = PLAY + 2;  // PlayButton keeps room to grow 2 px on hover
constexpr double TRANSPORT_GAP = 18;
constexpr double TRANSPORT_W = BUTTON + TRANSPORT_GAP + PLAY_BOX + TRANSPORT_GAP + BUTTON;
constexpr double MUTE = 32;
constexpr double VOLUME_W = 72;
constexpr double BADGE_ABOVE = 8;

constexpr double TABS_X = 20;
constexpr double TABS_TOP = 20;
constexpr double TABS_END = 14;
constexpr double TAB_PAD_X = 14;
constexpr double TAB_PAD_Y = 6;
constexpr double TAB_GAP = 6;
constexpr double EXPAND = 32;
constexpr double EXPAND_ICON = 17;

// Expanded lyrics are bigger, centred and no wider than this.
constexpr double WIDE_SCALE = 1.2;
constexpr double WIDE_MAX = 760;

QString qs(const std::string& s) { return QString::fromStdString(s); }

QFont titleFont(double size) {
    QFont f = type::display();
    f.setPointSizeF(size * 0.75);
    f.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * size);
    return f;
}

QFont tabFont() {
    QFont f = type::body();
    f.setWeight(QFont::DemiBold);
    return f;
}

/// Splits `text` into what fits on a first line `width` wide and the rest (the old UI toolkit's maxLines = 2; the second line
/// elides itself).
std::pair<QString, QString> twoLines(const QString& text, const QFont& font, double width) {
    QTextLayout layout(text, font);
    layout.beginLayout();
    QTextLine first = layout.createLine();
    first.setLineWidth(std::max(width, 1.0));
    layout.endLayout();
    const int cut = first.textLength();
    return {text.left(cut).trimmed(), text.mid(cut).trimmed()};
}

void place(QQuickItem* item, double x, double y, double w, double h) {
    item->setPosition(QPointF(std::round(x), std::round(y)));
    item->setSize(QSizeF(w, h));
}

/// Text at its own height, its top at `y`; `width` 0 means its own width.
void placeText(Text* text, double x, double y, double width = 0) {
    text->setPosition(QPointF(std::round(x), std::round(y)));
    text->setSize(QSizeF(width > 0 ? width : text->implicitWidth(), text->implicitHeight()));
}

}  // namespace

NowPlayingLayout parseNowPlayingLayout(const std::string& name) {
    return name == "Spread" ? NowPlayingLayout::Spread : NowPlayingLayout::Card;
}

const char* nowPlayingLayoutName(NowPlayingLayout layout) {
    return layout == NowPlayingLayout::Spread ? "Spread" : "Card";
}

/// "Up next" / "Lyrics" over the side panel: a label that turns black while the white selection pill is under it.
class NowPlayingTab : public Pressable {
public:
    NowPlayingTab(const QString& label, QQuickItem* parent) : Pressable(parent) {
        text_ = new Text(label, tabFont(), colors::OnBg, this);
        text_->setPosition(QPointF(TAB_PAD_X, TAB_PAD_Y));
        setSize(QSizeF(text_->implicitWidth() + 2 * TAB_PAD_X, text_->implicitHeight() + 2 * TAB_PAD_Y));
    }
    void setSelected(bool selected) { text_->setColor(selected ? colors::Bg : colors::OnBg); }

private:
    Text* text_;
};

NowPlaying::NowPlaying(UiContext& ui, services::PlayerActions& player, QQuickItem* parent)
    : QQuickItem(parent), player_(player) {
    // The art is what this screen's glass looks through, so it gets its own backdrop.
    art_ = new QQuickItem(this);
    ambient_ = new AmbientCover(ui, AMBIENT_DIM, AMBIENT_BLUR, art_);
    backdrop_ = std::make_unique<Backdrop>(art_, this);
    ui_ = std::make_unique<UiContext>(UiContext{ui.glass, ui.covers, *backdrop_, *backdrop_});

    dim_ = new RoundedRect(this);
    dim_->setColor(QColor::fromRgbF(0, 0, 0, static_cast<float>(EXPAND_DIM)));
    dim_->setVisible(false);

    column_ = new QQuickItem(this);
    back_ = new IconButton(*ui_, QStringLiteral("keyboard_arrow_down"), QStringLiteral("Back to library"), column_, BACK, 26);
    artSlot_ = new QQuickItem(column_);
    caseIn_ = new Tween(1, [this](double) { polish(); }, this);

    card_ = new Glass(*backdrop_, ui.glass, GlassKind::Card, RADIUS, column_);
    controls_ = new QQuickItem(column_);
    for (Text*& line : title_) line = new Text(QString(), titleFont(TITLE_SIZE), colors::OnBg, controls_);
    detail_ = new Text(QString(), type::body(), colors::OnTintMuted, controls_);
    heart_ = new IconButton(*ui_, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), controls_, HEART,
                            HEART * 0.55);
    stars_ = new player::RatingStars(controls_);
    elapsed_ = new Text(QString(), type::num(), colors::OnBgMuted, controls_);
    seek_ = new ThinSlider(*ui_, controls_);
    total_ = new Text(QString(), type::num(), colors::OnBgMuted, controls_);
    mute_ = new IconButton(*ui_, QStringLiteral("volume_up"), QStringLiteral("Mute"), controls_, MUTE, 18);
    mute_->setTint(colors::OnBgMuted);
    volume_ = new ThinSlider(*ui_, controls_);
    previous_ = new IconButton(*ui_, QStringLiteral("skip_previous"), QStringLiteral("Previous"), controls_, BUTTON, BUTTON_ICON);
    play_ = new PlayButton(*ui_, PLAY, controls_);
    next_ = new IconButton(*ui_, QStringLiteral("skip_next"), QStringLiteral("Next"), controls_, BUTTON, BUTTON_ICON);
    mix_ = new PillButton(*ui_, QStringLiteral("Mix this"), true, QStringLiteral("shuffle"), controls_);
    badge_ = new Text(QString(), type::label(), colors::OnBgMuted, controls_);

    panel_ = new Glass(*backdrop_, ui.glass, GlassKind::Card, RADIUS, this);
    panelBox_ = new QQuickItem(this);
    tabPill_ = new RoundedRect(panelBox_);
    tabPill_->setColor(colors::OnBg);
    tabs_[0] = new NowPlayingTab(QStringLiteral("Up next"), panelBox_);
    tabs_[1] = new NowPlayingTab(QStringLiteral("Lyrics"), panelBox_);
    tabs_[0]->setSelected(true);
    tabSlide_ = new Tween(0, [this](double) { polish(); }, this);
    expand_ = new IconButton(*ui_, QStringLiteral("open_in_full"), QStringLiteral("Expand lyrics"), panelBox_, EXPAND,
                             EXPAND_ICON);
    expand_->setTint(colors::OnBgMuted);
    expand_->setVisible(false);
    expandShown_ = new Tween(0, [this](double v) {
        expand_->setOpacity(v);
        expand_->setVisible(v > 0);
        polish();
    }, this);
    queue_ = new QueuePanel(*ui_, player, false, panelBox_);
    queue_->setTiles(layout_ == NowPlayingLayout::Spread);
    lyricsView_ = new lyrics::LyricsView(ui.glass, player, panelBox_);
    lyricsView_->setVisible(false);

    auto relayout = [this](double) { polish(); };
    spread_ = new Tween(0, relayout, this);
    caseAlpha_ = new Tween(1, relayout, this);
    lyricsAlpha_ = new Tween(1, relayout, this);
    wideSwap_.setSingleShot(true);
    connect(&wideSwap_, &QTimer::timeout, this, &NowPlaying::finishExpand);

    ticker_ = new player::FrameTicker([this](std::int64_t dt) {
        clock_.advance(dt);
        showPosition();
    }, this);

    connect(back_, &Pressable::clicked, this, &NowPlaying::closeRequested);
    connect(tabs_[0], &Pressable::clicked, this, [this] { emit lyricsRequested(false); });
    connect(tabs_[1], &Pressable::clicked, this, [this] { emit lyricsRequested(true); });
    connect(expand_, &Pressable::clicked, this, [this] { emit lyricsExpandRequested(!expanded_); });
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
    connect(mix_, &Pressable::clicked, &player_, [this] { player_.mixFromCurrent(); });

    connect(&player_, &services::PlayerActions::stateChanged, this, &NowPlaying::onState);
    onState();
}

NowPlaying::~NowPlaying() = default;

void NowPlaying::setWindowFilled(bool filled) {
    if (filled == windowFilled_) return;
    windowFilled_ = filled;
    polish();
}

void NowPlaying::setLayout(NowPlayingLayout layout) {
    if (layout == layout_) return;
    layout_ = layout;
    const double size = layout == NowPlayingLayout::Card ? TITLE_SIZE : SPREAD_TITLE_SIZE;
    for (Text* line : title_) line->setFont(titleFont(size));
    queue_->setTiles(layout == NowPlayingLayout::Spread);
    polish();
}

void NowPlaying::setLyrics(bool show) {
    if (show == lyrics_) return;
    lyrics_ = show;
    tabs_[0]->setSelected(!show);
    tabs_[1]->setSelected(show);
    queue_->setVisible(!show);
    lyricsView_->setVisible(show);
    updateLyricsActive();
    tabSlide_->to(show ? 1 : 0, motion::MOVE);
    expandShown_->to(show ? 1 : 0, motion::QUICK);
    polish();
}

void NowPlaying::setLyricsFeed(lyrics::LyricsFeed* feed) { lyricsView_->setFeed(feed); }

// Player NowPlaying's LaunchedEffect(expanded): the leaving things fade out fast, then the lyrics change width and
// size while unseen and fade back in. The panel's spread moves on its own over MOVE.
void NowPlaying::setLyricsExpanded(bool expanded) {
    if (expanded == expanded_) return;
    expanded_ = expanded;
    expand_->setIcon(expanded ? QStringLiteral("close_fullscreen") : QStringLiteral("open_in_full"));
    expand_->setObjectName(expanded ? QStringLiteral("Collapse lyrics") : QStringLiteral("Expand lyrics"));
    wideSwap_.stop();
    if (ui_->glass.reduceMotion()) {
        spread_->jump(expanded ? 1 : 0);
        caseAlpha_->jump(expanded ? 0 : 1);
        lyricsAlpha_->jump(1);
        lyricsWide_ = expanded;
        polish();
        return;
    }
    spread_->to(expanded ? 1 : 0, motion::MOVE);
    bool fading = false;
    if (lyricsWide_ != expanded) {
        lyricsAlpha_->to(0, motion::FADE_OUT_FAST);
        fading = true;
    }
    if (expanded) {
        caseAlpha_->to(0, motion::FADE_OUT_FAST);
        fading = true;
    }
    if (fading) wideSwap_.start(motion::ms(motion::FADE_OUT_FAST));
    else finishExpand();
}

void NowPlaying::finishExpand() {
    lyricsWide_ = expanded_;
    lyricsAlpha_->to(1, motion::FADE_IN_AFTER, motion::FADE_IN_DELAY);
    if (!expanded_) caseAlpha_->to(1, motion::FADE_IN_AFTER, motion::FADE_IN_DELAY);
    polish();
}

// The lyrics load and follow the song only while someone can see them.
void NowPlaying::updateLyricsActive() { lyricsView_->setActive(lyrics_ && isVisible()); }

void NowPlaying::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged) updateLyricsActive();
}

void NowPlaying::onState() {
    state_ = player_.state();
    const Song* song = state_.current();
    const std::string id = song ? song->id : std::string();
    songId_ = id;

    const QString cover = song && song->coverArt ? qs(*song->coverArt) : QString();
    ambient_->setCover(cover);
    showCase(song);

    title_[0]->setText(song ? qs(song->title) : QStringLiteral("Nothing playing"));
    QStringList detail;
    if (song && song->artist) detail << qs(*song->artist);
    if (song && song->album) detail << qs(*song->album);
    detail_->setText(detail.join(QStringLiteral(" · ")));

    heart_->setVisible(song != nullptr);
    stars_->setVisible(song != nullptr);
    mix_->setVisible(song != nullptr);
    if (song) {
        const auto star = starred_.find(id);
        const bool starred = star != starred_.end() ? star->second : song->starred;
        starred_[id] = starred;
        heart_->setIcon(starred ? QStringLiteral("favorite") : QStringLiteral("favorite_border"));
        heart_->setTint(starred ? colors::OnBg : colors::OnBgMuted);
        const auto rating = ratings_.find(id);
        stars_->setRating(rating != ratings_.end() ? rating->second : song->userRating.value_or(0));
    }

    play_->setPlaying(state_.playing);
    total_->setText(player::formatTime(state_.durationMs));
    clock_.report(state_.positionMs, state_.playing);
    if (state_.playing) ticker_->run();
    else ticker_->stop();
    showPosition();

    badge_->setText(player::audioPathLabel(state_.path, state_.volume).value_or(QString()));
    mute_->setIcon(player::volumeIcon(state_.volume));
    volume_->setValue(state_.volume / 100.0);
    polish();
}

player::CaseAndDisc* NowPlaying::leavingCase() const { return leaving_.data(); }

void NowPlaying::setFading(bool fading) {
    if (fading == fading_) return;
    fading_ = fading;
    polish();
}

void NowPlaying::showCase(const Song* song) {
    const QString key = player::caseKey(song);
    if (case_ && key == caseKey_) {
        case_->setSong(song);
        case_->setPlaying(state_.playing);
        return;
    }
    // Shown for the first time, or while nobody is looking: no transition, as the old UI toolkit composes it afresh.
    const bool animate = case_ && isVisible();
    caseKey_ = key;
    delete leaving_.data();
    if (animate) {
        leaving_ = case_;
        player::CaseAndDisc* old = case_;
        // One picture from here on, made before the new case so the new one draws over it.
        old->setOneLayer(true);
        // Only the case and disc on show carry to the player bar.
        shared::tag(old->jewelCase(), QString());
        shared::tag(old->disc(), QString());
        auto* fade = new Tween(old->fade(), [old](double v) { old->setFade(v); }, old);
        auto* slide = new Tween(0, [old](double t) {
            old->setX(-t * CASE_SLIDE * old->width());
            if (t >= 1) old->deleteLater();
        }, old);
        fade->to(0, motion::QUICK);
        slide->to(1, motion::MOVE);
    } else {
        delete case_;
    }
    case_ = new player::CaseAndDisc(*ui_, state_.playing, artSlot_);
    case_->setSong(song);
    if (animate) {
        caseIn_->jump(0);
        caseIn_->to(1, motion::MOVE);
    } else {
        caseIn_->jump(1);
    }
}

void NowPlaying::showPosition() {
    const std::int64_t duration = state_.durationMs;
    std::int64_t position = std::max<std::int64_t>(clock_.position(), 0);
    if (duration > 0) position = std::min(position, duration);
    const std::int64_t shown = dragging_ ? player::seekMs(*dragging_, duration) : position;
    const QString time = player::formatTime(shown);
    if (time != elapsed_->text()) elapsed_->setText(time);
    seek_->setValue(dragging_.value_or(player::seekFraction(position, duration)));
}

void NowPlaying::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

void NowPlaying::updatePolish() {
    const double w = width();
    const double h = height();
    const double spread = spread_->value();
    const bool card = layout_ == NowPlayingLayout::Card;
    art_->setSize(size());
    ambient_->setSize(size());

    const double panelW = std::min(sidePanelWidth(windowFilled_, w), w);
    const double left = w - panelW;
    // The dim behind expanded lyrics fades in over the rest of the window, rather than sliding an edge across.
    place(dim_, 0, 0, left, h);
    dim_->setOpacity(spread);
    dim_->setVisible(spread > 0);

    // The left column: back button, the art filling what the controls leave, the controls at the bottom.
    const double caseAlpha = caseAlpha_->value();
    column_->setVisible(spread < 1 || caseAlpha > 0);
    column_->setOpacity(caseAlpha);
    place(column_, -spread * EXPAND_DRIFT, 0, left, h);
    const double colX = PAD_START;
    const double colW = std::max(0.0, left - PAD_START - PAD_END);
    place(back_, colX, PAD_TOP, BACK, BACK);
    const double blockTop = card ? layoutCard(colX, colW, h - PAD_BOTTOM) : layoutSpread(colX, colW, h - PAD_BOTTOM);

    const double artTop = PAD_TOP + BACK + ART_PAD;
    const double artH = std::max(0.0, blockTop - ART_PAD - artTop);
    place(artSlot_, colX, artTop, colW, artH);
    const double in = caseIn_->value();
    case_->setFade(in);
    // The column fading as the lyrics expand fades the pair too: one picture then as well.
    case_->setOneLayer(fading_ || (caseAlpha > 0 && caseAlpha < 1));
    case_->setPosition(QPointF((1 - in) * CASE_SLIDE * colW, 0));
    case_->setSize(QSizeF(colW, artH));

    // The panel widens over the window as the lyrics expand; in Card it is a floating glass card until then.
    const double panelNow = panelW + (w - panelW) * spread;
    const double inset = card ? PANEL_INSET * (1 - spread) : 0;
    const QRectF panel(w - panelNow + inset, inset, panelNow - 2 * inset, h - 2 * inset);
    panel_->setVisible(card && spread < 1);
    place(panel_, panel.x(), panel.y(), panel.width(), panel.height());
    layoutPanel(panel, panelW - 2 * inset, w);
}

double NowPlaying::layoutCard(double x0, double width, double bottom) {
    card_->setVisible(true);
    const double cardW = std::min(width, CARD_MAX);
    const double inner = cardW - 2 * CARD_PAD_X;
    const bool song = !songId_.empty();
    const double heartsW = song ? HEART + 2 + stars_->width() : 0;
    const double titleW = std::max(1.0, inner - (song ? heartsW + TITLE_GAP : 0));
    const QString full = state_.current() ? qs(state_.current()->title) : QStringLiteral("Nothing playing");
    auto [first, rest] = twoLines(full, titleFont(TITLE_SIZE), titleW);
    title_[0]->setText(first);
    title_[1]->setText(rest);
    title_[1]->setVisible(!rest.isEmpty());

    const double lineH = title_[0]->implicitHeight();
    const double titleH = lineH * (rest.isEmpty() ? 1 : 2);
    const bool badge = !badge_->text().isEmpty();
    const double cardH = CARD_PAD_Y + titleH + detail_->implicitHeight() + SEEK_ABOVE + SLIDER_H + CONTROLS_ABOVE +
                         PLAY_BOX + BADGE_ABOVE + (badge ? badge_->implicitHeight() : 0) + CARD_PAD_Y;
    const QRectF card(x0 + (width - cardW) / 2, bottom - cardH, cardW, cardH);
    place(card_, card.x(), card.y(), card.width(), card.height());
    place(controls_, card.x(), card.y(), card.width(), card.height());

    const double x = CARD_PAD_X;
    double y = CARD_PAD_Y;
    // Title (up to two lines) with the heart and stars at the end of its first line.
    placeText(title_[0], x, y, titleW);
    placeText(title_[1], x, y + lineH, titleW);
    const double heartX = x + inner - heartsW;
    place(heart_, heartX, y + (lineH - HEART) / 2, HEART, HEART);
    stars_->setPosition(QPointF(std::round(heartX + HEART + 2), std::round(y + (lineH - stars_->height()) / 2)));
    y += titleH;
    placeText(detail_, x, y, inner);
    y += detail_->implicitHeight() + SEEK_ABOVE;

    // Seek bar: elapsed, slider, total (Player SeekBar).
    const double seekMid = y + SLIDER_H / 2;
    placeText(elapsed_, x, seekMid - elapsed_->implicitHeight() / 2);
    place(seek_, x + TIME_W, y, std::max(0.0, inner - 2 * TIME_W), SLIDER_H);
    placeText(total_, x + inner - TIME_W + 8, seekMid - total_->implicitHeight() / 2);
    y += SLIDER_H + CONTROLS_ABOVE;

    // Volume on the left, the big transport in the middle, Mix this on the right.
    const double mid = y + PLAY_BOX / 2;
    place(mute_, x, mid - MUTE / 2, MUTE, MUTE);
    place(volume_, x + MUTE, mid - SLIDER_H / 2, VOLUME_W, SLIDER_H);
    const double tx = x + (inner - TRANSPORT_W) / 2;
    place(previous_, tx, mid - BUTTON / 2, BUTTON, BUTTON);
    place(play_, tx + BUTTON + TRANSPORT_GAP, y, PLAY_BOX, PLAY_BOX);
    place(next_, tx + BUTTON + TRANSPORT_GAP + PLAY_BOX + TRANSPORT_GAP, mid - BUTTON / 2, BUTTON, BUTTON);
    const QSizeF pill(mix_->implicitWidth(), mix_->implicitHeight());
    place(mix_, x + inner - pill.width(), mid - pill.height() / 2, pill.width(), pill.height());
    y += PLAY_BOX + BADGE_ABOVE;

    badge_->setVisible(badge);
    placeText(badge_, x + (inner - badge_->implicitWidth()) / 2, y);
    return card.top();
}

// Player's open layout: title, artist · album and seek bar, then the transport, volume and Mix this in one row and
// the badge under it, straight on the art.
double NowPlaying::layoutSpread(double x0, double width, double bottom) {
    card_->setVisible(false);
    const double blockW = std::min(width, SPREAD_MAX);
    const bool song = !songId_.empty();
    const double heartsW = song ? HEART + 2 + stars_->width() : 0;
    const double titleW = std::max(1.0, blockW - (song ? heartsW + TITLE_GAP : 0));
    const QString full = state_.current() ? qs(state_.current()->title) : QStringLiteral("Nothing playing");
    auto [first, rest] = twoLines(full, titleFont(SPREAD_TITLE_SIZE), titleW);
    title_[0]->setText(first);
    title_[1]->setText(rest);
    title_[1]->setVisible(!rest.isEmpty());

    const double titleH = SPREAD_TITLE_LINE * (rest.isEmpty() ? 1 : 2);
    const bool badge = !badge_->text().isEmpty();
    const double blockH = titleH + detail_->implicitHeight() + SPREAD_SEEK_ABOVE + SLIDER_H + SPREAD_CONTROLS_ABOVE +
                          PLAY_BOX + (badge ? SPREAD_BADGE_ABOVE + badge_->implicitHeight() : 0);
    const QRectF block(x0 + (width - blockW) / 2, bottom - blockH, blockW, blockH);
    place(controls_, block.x(), block.y(), block.width(), block.height());

    double y = 0;
    const double lineDy = (SPREAD_TITLE_LINE - title_[0]->implicitHeight()) / 2;
    placeText(title_[0], 0, y + lineDy, titleW);
    placeText(title_[1], 0, y + SPREAD_TITLE_LINE + lineDy, titleW);
    const double heartX = blockW - heartsW;
    place(heart_, heartX, y + (SPREAD_TITLE_LINE - HEART) / 2, HEART, HEART);
    stars_->setPosition(QPointF(std::round(heartX + HEART + 2), std::round(y + (SPREAD_TITLE_LINE - stars_->height()) / 2)));
    y += titleH;
    placeText(detail_, 0, y, blockW);
    y += detail_->implicitHeight() + SPREAD_SEEK_ABOVE;

    const double seekMid = y + SLIDER_H / 2;
    placeText(elapsed_, 0, seekMid - elapsed_->implicitHeight() / 2);
    place(seek_, TIME_W, y, std::max(0.0, blockW - 2 * TIME_W), SLIDER_H);
    placeText(total_, blockW - TIME_W + 8, seekMid - total_->implicitHeight() / 2);
    y += SLIDER_H + SPREAD_CONTROLS_ABOVE;

    // Transport first, then the volume, and Mix this pushed to the end.
    const double mid = y + PLAY_BOX / 2;
    place(previous_, 0, mid - BUTTON / 2, BUTTON, BUTTON);
    place(play_, BUTTON + TRANSPORT_GAP, y, PLAY_BOX, PLAY_BOX);
    place(next_, BUTTON + TRANSPORT_GAP + PLAY_BOX + TRANSPORT_GAP, mid - BUTTON / 2, BUTTON, BUTTON);
    const double volumeX = TRANSPORT_W + SPREAD_VOLUME_GAP;
    place(mute_, volumeX, mid - MUTE / 2, MUTE, MUTE);
    place(volume_, volumeX + MUTE, mid - SLIDER_H / 2, VOLUME_W, SLIDER_H);
    const QSizeF pill(mix_->implicitWidth(), mix_->implicitHeight());
    place(mix_, blockW - pill.width(), mid - pill.height() / 2, pill.width(), pill.height());
    y += PLAY_BOX + SPREAD_BADGE_ABOVE;

    badge_->setVisible(badge);
    placeText(badge_, 0, y);
    return block.top();
}

void NowPlaying::layoutPanel(const QRectF& panel, double narrowWidth, double windowWidth) {
    place(panelBox_, panel.x(), panel.y(), panel.width(), panel.height());
    double tx = TABS_X;
    for (NowPlayingTab* tab : tabs_) {
        tab->setPosition(QPointF(std::round(tx), TABS_TOP));
        tx += tab->width() + TAB_GAP;
    }
    // The white pill slides between the tabs (the old app's LiquidSelector, without the liquid).
    const double t = tabSlide_->value();
    const QRectF a(tabs_[0]->position(), tabs_[0]->size());
    const QRectF b(tabs_[1]->position(), tabs_[1]->size());
    tabPill_->setPosition(QPointF(a.x() + (b.x() - a.x()) * t, a.y()));
    tabPill_->setSize(QSizeF(a.width() + (b.width() - a.width()) * t, a.height()));
    tabPill_->setRadius(a.height() / 2);

    // The expand button sits at the end of the tab row while the lyrics are showing.
    const bool button = expandShown_->value() > 0;
    const double rowH = std::max(a.height(), button ? EXPAND : 0.0);
    place(expand_, panel.width() - TABS_END - EXPAND, TABS_TOP + (rowH - EXPAND) / 2, EXPAND, EXPAND);

    const double top = TABS_TOP + rowH;
    const double below = std::max(0.0, panel.height() - top);
    place(queue_, 0, top, panel.width(), below);
    // Wide lyrics span the window, not the panel still growing around them; narrow ones hug the panel's right edge.
    const double lyricsW = lyricsWide_ ? windowWidth : narrowWidth;
    place(lyricsView_, panel.width() - lyricsW, top, lyricsW, below);
    lyricsView_->setOpacity(lyricsAlpha_->value());
    if (lyricsWide_) lyricsView_->setLook(WIDE_SCALE, true, WIDE_MAX);
    else lyricsView_->setLook(1, false, std::numeric_limits<double>::infinity());
}

}  // namespace apollo::ui
