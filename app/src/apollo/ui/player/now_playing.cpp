// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/now_playing.hpp"

#include <QStringList>
#include <QTextLayout>
#include <algorithm>
#include <cmath>
#include <utility>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/ambient/ambient_cover.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/player/player_text.hpp"
#include "apollo/ui/player/queue_panel.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Sizes from player/Player NowPlaying (Card layout) and its parts, in logical pixels.
constexpr double AMBIENT_DIM = 0.6;
constexpr double AMBIENT_BLUR = 110;
constexpr double PANEL = 420;  // WindowSize sidePanelWidth for a window that isn't filled
constexpr double PANEL_INSET = 16;
constexpr double RADIUS = 30;
constexpr double PAD_START = 40;
constexpr double PAD_END = 24;
constexpr double PAD_TOP = 24;
constexpr double PAD_BOTTOM = 28;
constexpr double BACK = 40;
constexpr double ART_PAD = 12;
constexpr double ART_MAX = 520;
constexpr double ART_RADIUS = 14;

constexpr double CARD_MAX = 620;
constexpr double CARD_PAD_X = 26;
constexpr double CARD_PAD_Y = 22;
constexpr double TITLE_SIZE = 26;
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
constexpr double MUTE = 32;
constexpr double VOLUME_W = 72;
constexpr double BADGE_ABOVE = 8;

constexpr double TABS_X = 20;
constexpr double TABS_TOP = 20;
constexpr double TAB_PAD_X = 14;
constexpr double TAB_PAD_Y = 6;
constexpr double TAB_GAP = 6;
constexpr double LYRICS_PAD = 24;

QString qs(const std::string& s) { return QString::fromStdString(s); }

QFont titleFont() {
    QFont f = type::display();
    f.setPointSizeF(TITLE_SIZE * 0.75);
    f.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * TITLE_SIZE);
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

    back_ = new IconButton(*ui_, QStringLiteral("keyboard_arrow_down"), QStringLiteral("Back to library"), this, BACK, 26);
    cover_ = new CoverImage(ui.covers, this);
    cover_->setRadius(ART_RADIUS);

    card_ = new Glass(*backdrop_, ui.glass, GlassKind::Card, RADIUS, this);
    for (Text*& line : title_) line = new Text(QString(), titleFont(), colors::OnBg, card_);
    detail_ = new Text(QString(), type::body(), colors::OnTintMuted, card_);
    heart_ = new IconButton(*ui_, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), card_, HEART,
                            HEART * 0.55);
    stars_ = new player::RatingStars(card_);
    elapsed_ = new Text(QString(), type::num(), colors::OnBgMuted, card_);
    seek_ = new ThinSlider(*ui_, card_);
    total_ = new Text(QString(), type::num(), colors::OnBgMuted, card_);
    mute_ = new IconButton(*ui_, QStringLiteral("volume_up"), QStringLiteral("Mute"), card_, MUTE, 18);
    mute_->setTint(colors::OnBgMuted);
    volume_ = new ThinSlider(*ui_, card_);
    previous_ = new IconButton(*ui_, QStringLiteral("skip_previous"), QStringLiteral("Previous"), card_, BUTTON, BUTTON_ICON);
    play_ = new PlayButton(*ui_, PLAY, card_);
    next_ = new IconButton(*ui_, QStringLiteral("skip_next"), QStringLiteral("Next"), card_, BUTTON, BUTTON_ICON);
    mix_ = new PillButton(*ui_, QStringLiteral("Mix this"), true, QStringLiteral("shuffle"), card_);
    badge_ = new Text(QString(), type::label(), colors::OnBgMuted, card_);

    panel_ = new Glass(*backdrop_, ui.glass, GlassKind::Card, RADIUS, this);
    tabPill_ = new RoundedRect(panel_);
    tabPill_->setColor(colors::OnBg);
    tabs_[0] = new NowPlayingTab(QStringLiteral("Up next"), panel_);
    tabs_[1] = new NowPlayingTab(QStringLiteral("Lyrics"), panel_);
    tabs_[0]->setSelected(true);
    tabSlide_ = new Tween(0, [this](double) { polish(); }, this);
    queue_ = new QueuePanel(*ui_, player, false, panel_);
    lyricsNote_ = new Text(QStringLiteral("Lyrics will show here."), type::body(), colors::OnBgMuted, panel_);
    lyricsNote_->setVisible(false);

    ticker_ = new player::FrameTicker([this](std::int64_t dt) {
        clock_.advance(dt);
        showPosition();
    }, this);

    connect(back_, &Pressable::clicked, this, &NowPlaying::closeRequested);
    connect(tabs_[0], &Pressable::clicked, this, [this] { emit lyricsRequested(false); });
    connect(tabs_[1], &Pressable::clicked, this, [this] { emit lyricsRequested(true); });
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

void NowPlaying::setLyrics(bool show) {
    if (show == lyrics_) return;
    lyrics_ = show;
    tabs_[0]->setSelected(!show);
    tabs_[1]->setSelected(show);
    queue_->setVisible(!show);
    lyricsNote_->setVisible(show);
    tabSlide_->to(show ? 1 : 0, motion::MOVE);
    polish();
}

void NowPlaying::onState() {
    state_ = player_.state();
    const Song* song = state_.current();
    const std::string id = song ? song->id : std::string();
    songId_ = id;

    const QString cover = song && song->coverArt ? qs(*song->coverArt) : QString();
    ambient_->setCover(cover);
    cover_->setCover(cover);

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
    art_->setSize(size());
    ambient_->setSize(size());

    // The left column: back button, the cover filling what the card leaves, the card at the bottom.
    const double panelW = std::min(PANEL, w);
    const double left = w - panelW;
    const double colX = PAD_START;
    const double colW = std::max(0.0, left - PAD_START - PAD_END);
    place(back_, colX, PAD_TOP, BACK, BACK);

    const double cardW = std::min(colW, CARD_MAX);
    const double inner = cardW - 2 * CARD_PAD_X;
    const bool song = !songId_.empty();
    const double heartsW = song ? HEART + 2 + stars_->width() : 0;
    const double titleW = std::max(1.0, inner - (song ? heartsW + TITLE_GAP : 0));
    const QString full = state_.current() ? qs(state_.current()->title) : QStringLiteral("Nothing playing");
    auto [first, rest] = twoLines(full, titleFont(), titleW);
    title_[0]->setText(first);
    title_[1]->setText(rest);
    title_[1]->setVisible(!rest.isEmpty());

    const double lineH = title_[0]->implicitHeight();
    const double titleH = lineH * (rest.isEmpty() ? 1 : 2);
    const bool badge = !badge_->text().isEmpty();
    const double cardH = CARD_PAD_Y + titleH + detail_->implicitHeight() + SEEK_ABOVE + SLIDER_H + CONTROLS_ABOVE +
                         PLAY_BOX + BADGE_ABOVE + (badge ? badge_->implicitHeight() : 0) + CARD_PAD_Y;
    const QRectF card(colX + (colW - cardW) / 2, h - PAD_BOTTOM - cardH, cardW, cardH);
    layoutCard(card);

    const double artTop = PAD_TOP + BACK + ART_PAD;
    const double artBottom = card.top() - ART_PAD;
    const double side = std::max(0.0, std::min({artBottom - artTop, colW, ART_MAX}));
    place(cover_, colX + (colW - side) / 2, artTop + (artBottom - artTop - side) / 2, side, side);

    layoutPanel(QRectF(left + PANEL_INSET, PANEL_INSET, panelW - 2 * PANEL_INSET, h - 2 * PANEL_INSET));
}

void NowPlaying::layoutCard(const QRectF& card) {
    place(card_, card.x(), card.y(), card.width(), card.height());
    const double x = CARD_PAD_X;
    const double inner = card.width() - 2 * CARD_PAD_X;
    double y = CARD_PAD_Y;

    // Title (up to two lines) with the heart and stars at the end of its first line.
    const double lineH = title_[0]->implicitHeight();
    const double heartsW = songId_.empty() ? 0 : HEART + 2 + stars_->width();
    const double titleW = inner - (heartsW > 0 ? heartsW + TITLE_GAP : 0);
    placeText(title_[0], x, y, titleW);
    placeText(title_[1], x, y + lineH, titleW);
    const double heartX = x + inner - heartsW;
    place(heart_, heartX, y + (lineH - HEART) / 2, HEART, HEART);
    stars_->setPosition(QPointF(std::round(heartX + HEART + 2), std::round(y + (lineH - stars_->height()) / 2)));
    y += lineH * (title_[1]->text().isEmpty() ? 1 : 2);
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
    const double transportW = BUTTON + TRANSPORT_GAP + PLAY_BOX + TRANSPORT_GAP + BUTTON;
    const double tx = x + (inner - transportW) / 2;
    place(previous_, tx, mid - BUTTON / 2, BUTTON, BUTTON);
    place(play_, tx + BUTTON + TRANSPORT_GAP, y, PLAY_BOX, PLAY_BOX);
    place(next_, tx + BUTTON + TRANSPORT_GAP + PLAY_BOX + TRANSPORT_GAP, mid - BUTTON / 2, BUTTON, BUTTON);
    const QSizeF pill(mix_->implicitWidth(), mix_->implicitHeight());
    place(mix_, x + inner - pill.width(), mid - pill.height() / 2, pill.width(), pill.height());
    y += PLAY_BOX + BADGE_ABOVE;

    badge_->setVisible(!badge_->text().isEmpty());
    placeText(badge_, x + (inner - badge_->implicitWidth()) / 2, y);
}

void NowPlaying::layoutPanel(const QRectF& panel) {
    place(panel_, panel.x(), panel.y(), panel.width(), panel.height());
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

    const double top = TABS_TOP + a.height();
    place(queue_, 0, top, panel.width(), std::max(0.0, panel.height() - top));
    placeText(lyricsNote_, LYRICS_PAD, top + LYRICS_PAD, panel.width() - 2 * LYRICS_PAD);
}

}  // namespace apollo::ui
