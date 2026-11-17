// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/lyrics/lyrics_view.hpp"

#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/lyrics/lyric_row.hpp"
#include "apollo/ui/lyrics/lyrics_feed.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui::lyrics {

namespace {

// LyricsView: the list starts TOP_FADE + 8 down and can scroll its last line to the middle; lines keep at least
// 20 px from the sides; the note sits 24 px in.
constexpr double TOP_PAD = TOP_FADE + 8;
constexpr double MIN_SIDE = 20;
constexpr double NOTE_PAD = 24;
// glideTo: the error left shrinks by e^(-dt/τ) each frame; it stops once settled after MOVE + 120 ms.
constexpr double GLIDE_TAU_MS = 90;
constexpr int GLIDE_SETTLE_EXTRA_MS = 120;

QString qs(const std::string& s) { return QString::fromStdString(s); }

}  // namespace

/// The list's scroll view, telling the lyrics when the listener turns the wheel (the old app's watchUserScroll).
class LyricsScroll : public ScrollView {
public:
    LyricsScroll(std::function<void()> onUser, QQuickItem* parent) : ScrollView(parent), onUser_(std::move(onUser)) {}

protected:
    void wheelEvent(QWheelEvent* event) override {
        ScrollView::wheelEvent(event);
        if (event->isAccepted()) onUser_();
    }

private:
    std::function<void()> onUser_;
};

LyricsView::LyricsView(GlassPrefs& glass, services::PlayerActions& player, QQuickItem* parent)
    : QQuickItem(parent), glass_(glass), player_(player) {
    loader_ = new LyricsLoader(this);
    scroll_ = new LyricsScroll([this] { userScrolled(); }, this);
    message_ = new Text(QString(), type::body(), colors::OnBgMuted, this);
    message_->setPosition(QPointF(NOTE_PAD, NOTE_PAD));
    message_->setVisible(false);

    followResume_.setSingleShot(true);
    connect(&followResume_, &QTimer::timeout, this, [this] {
        following_ = true;
        startGlide();
    });
    ticker_ = new player::FrameTicker([this](std::int64_t dt) { tick(dt); }, this);

    connect(loader_, &LyricsLoader::changed, this, &LyricsView::onLoaded);
    connect(scroll_, &ScrollView::scrolled, this, &LyricsView::applyMasks);
    connect(&player_, &services::PlayerActions::stateChanged, this, &LyricsView::onState);
    onState();
}

LyricsView::~LyricsView() = default;

void LyricsView::setFeed(LyricsFeed* feed) {
    loader_->setFeed(feed);
    if (active_) load();
}

void LyricsView::setActive(bool active) {
    if (active == active_) return;
    active_ = active;
    // Hidden lyrics don't load or poll; what was found stays on screen for when they come back.
    if (active) load();
    else loader_->stop();
    runTicker();
}

void LyricsView::setLook(double scale, bool centred, double maxLineWidth) {
    if (scale == scale_ && centred == centred_ && maxLineWidth == maxLineWidth_) return;
    scale_ = scale;
    centred_ = centred;
    maxLineWidth_ = maxLineWidth;
    layoutRows();
    startGlide();
}

QString LyricsView::message() const { return message_->text(); }

void LyricsView::setNote(const QString& note) {
    message_->setText(note);
    message_->setVisible(!note.isEmpty());
}

double LyricsView::scrollOffset() const { return scroll_->offset(); }

void LyricsView::load() {
    const Song* song = state_.current();
    loader_->load(song ? std::optional<Song>(*song) : std::nullopt);
}

void LyricsView::onState() {
    state_ = player_.state();
    const Song* song = state_.current();
    const std::string id = song ? song->id : std::string();
    clock_.report(state_.positionMs, state_.playing);
    if (id != songId_) {
        // A new song starts a new list (the old app keys FocusLines by song id).
        songId_ = id;
        showLyrics(std::nullopt);
        setNote(QString());
        following_ = true;
        followResume_.stop();
        placedAt_.reset();
        scroll_->scrollTo(0);
        if (active_) load();
    }
    tick(0);
}

void LyricsView::onLoaded() {
    if (loader_->songId() != songId_) return;
    switch (loader_->status()) {
        case LyricsLoader::Status::Ready:
            setNote(QString());
            showLyrics(*loader_->lyrics());
            break;
        case LyricsLoader::Status::None:
            showLyrics(std::nullopt);
            setNote(songId_.empty() ? QStringLiteral("Nothing playing") : QStringLiteral("No lyrics found for this song"));
            break;
        case LyricsLoader::Status::Idle:
        case LyricsLoader::Status::Loading: break;
    }
}

void LyricsView::showLyrics(std::optional<Lyrics> lyrics) {
    if (lyrics == lyrics_) return;
    lyrics_ = std::move(lyrics);
    rows_ = lyrics_ ? rowsOf(*lyrics_) : std::vector<Row>();
    rebuild();
}

void LyricsView::rebuild() {
    for (LyricRow* item : items_) delete item;
    items_.clear();
    gliding_ = false;
    focus_ = -1;
    if (!lyrics_) {
        scroll_->setContentHeight(0);
        return;
    }
    const Lyrics& lyrics = *lyrics_;
    for (const Row& row : rows_) {
        LyricRow::Kind kind = LyricRow::Kind::Break;
        QString text;
        if (row.kind == Row::Kind::Line) {
            const LyricLine& line = lyrics.lines[static_cast<std::size_t>(row.line)];
            text = qs(line.text);
            // A blank line is a break while synced and a small gap otherwise.
            const bool blank = tokens(line.text).empty();
            kind = !blank ? LyricRow::Kind::Line : lyrics.synced ? LyricRow::Kind::Break : LyricRow::Kind::Spacer;
        }
        auto* item = new LyricRow(kind, text, [this] { polish(); }, scroll_->content());
        const std::optional<std::int64_t> target = kind == LyricRow::Kind::Spacer ? std::nullopt : seekTarget(lyrics, row);
        if (target) {
            connect(item, &Pressable::clicked, this, [this, at = *target] {
                following_ = true;
                followResume_.stop();
                player_.seek(at);
            });
        } else {
            item->setEnabled(false);
        }
        items_.push_back(item);
    }
    layoutRows();
    const int focus = lyrics.synced ? focusRow(lyrics, rows_, clock_.position() + LEAD_MS) : -1;
    applyFocus(focus, false);
}

void LyricsView::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

void LyricsView::updatePolish() { layoutRows(); }

void LyricsView::layoutRows() {
    const double w = width();
    const double h = height();
    scroll_->setSize(size());
    message_->setSize(QSizeF(std::max(0.0, w - 2 * NOTE_PAD), message_->implicitHeight()));
    const double side = std::max(MIN_SIDE, (w - maxLineWidth_) / 2);
    const double rowWidth = std::max(0.0, w - 2 * side);
    double y = TOP_PAD;
    for (LyricRow* item : items_) {
        item->setLook(rowWidth, scale_, centred_);
        item->setPosition(QPointF(side, y));
        y += item->height();
    }
    scroll_->setContentHeight(items_.empty() ? 0 : y + h / 2);
    applyMasks();
}

void LyricsView::applyMasks() {
    const double offset = scroll_->offset();
    for (LyricRow* item : items_) item->setMask(fadeMask(item->y() + item->height() / 2 - offset, height()));
}

double LyricsView::rowTop(int row) const { return items_[static_cast<std::size_t>(row)]->y(); }

void LyricsView::applyFocus(int focus, bool animate) {
    focus_ = focus;
    const bool synced = lyrics_ && lyrics_->synced;
    const bool move = animate && !glass_.reduceMotion();
    for (int r = 0; r < static_cast<int>(items_.size()); ++r) {
        const bool active = synced && r == focus;
        const int distance = synced ? std::abs(r - std::max(focus, 0)) : 0;
        const double blur = distance == 0 ? 0 : distance == 1 ? NEAR_BLUR : FAR_BLUR;
        items_[static_cast<std::size_t>(r)]->setFocus(active, blur, synced, move);
    }
    pulseMs_ = 0;
    updateSweep();
    startGlide();
}

void LyricsView::updateSweep() {
    if (!lyrics_ || focus_ < 0 || focus_ >= static_cast<int>(items_.size())) return;
    LyricRow* item = items_[static_cast<std::size_t>(focus_)];
    const Row& row = rows_[static_cast<std::size_t>(focus_)];
    const bool still = glass_.reduceMotion();
    if (item->kind() == LyricRow::Kind::Break) {
        item->setPulse(still ? 1 : pulse(pulseMs_));
        return;
    }
    const LyricLine& line = lyrics_->lines[static_cast<std::size_t>(row.line)];
    if (item->kind() != LyricRow::Kind::Line || !sweepable(line)) return;
    const std::int64_t at = clock_.position() + LEAD_MS;
    std::vector<float> fills;
    for (int w = 0; w < static_cast<int>(line.words->size()); ++w) {
        const float p = sweep(*lyrics_, row.line, w, at);
        fills.push_back(still ? (p > 0 ? 1.0f : 0.0f) : p);
    }
    item->setFills(std::move(fills));
}

// the old app's LaunchedEffect(focus, following, scale): glide the focus to a third of the way down, or put it there at
// once when the scale changed (everything reflowed) or motion is reduced.
void LyricsView::startGlide() {
    if (!following_ || focus_ < 0 || focus_ >= static_cast<int>(items_.size())) return;
    layoutRows();
    const double third = std::round(height() / 3);
    const double target = rowTop(focus_) - third;
    if (placedAt_ == scale_ && !glass_.reduceMotion()) {
        const double top = rowTop(focus_) - scroll_->offset();
        const bool visible = top + items_[static_cast<std::size_t>(focus_)]->height() > 0 && top < height();
        if (visible) {
            gliding_ = true;
            glideElapsed_ = 0;
        } else {
            scroll_->scrollTo(target, true);
        }
    } else {
        gliding_ = false;
        scroll_->scrollTo(target);
    }
    placedAt_ = scale_;
    runTicker();
}

// Re-aims every frame, because the rows resize while it moves (LyricsView glideTo).
void LyricsView::glide(std::int64_t dtMs) {
    if (!gliding_) return;
    if (!following_ || focus_ < 0 || focus_ >= static_cast<int>(items_.size())) {
        gliding_ = false;
        return;
    }
    glideElapsed_ += dtMs;
    const double third = std::round(height() / 3);
    const double before = scroll_->offset();
    const double error = rowTop(focus_) - before - third;
    const double step = error * (1 - std::exp(-static_cast<double>(dtMs) / motion::ms(static_cast<int>(GLIDE_TAU_MS))));
    scroll_->scrollTo(before + step);
    const double used = scroll_->offset() - before;
    const bool settled = glideElapsed_ > motion::ms(motion::MOVE) + GLIDE_SETTLE_EXTRA_MS;
    if (settled && (std::abs(error) < 0.5 || std::abs(used) < 0.01)) gliding_ = false;
}

void LyricsView::tick(std::int64_t dtMs) {
    clock_.advance(dtMs);
    pulseMs_ += dtMs;
    if (lyrics_ && lyrics_->synced) {
        const int focus = focusRow(*lyrics_, rows_, clock_.position() + LEAD_MS);
        if (focus != focus_) applyFocus(focus, true);
    }
    updateSweep();
    glide(dtMs);
    runTicker();
}

void LyricsView::userScrolled() {
    following_ = false;
    gliding_ = false;
    followResume_.start(FOLLOW_RESUME_MS);
}

void LyricsView::runTicker() {
    const bool pulsing = focus_ >= 0 && focus_ < static_cast<int>(items_.size()) &&
                         items_[static_cast<std::size_t>(focus_)]->kind() == LyricRow::Kind::Break;
    if (active_ && lyrics_ && (clock_.playing() || gliding_ || pulsing)) ticker_->run();
    else ticker_->stop();
}

}  // namespace apollo::ui::lyrics
