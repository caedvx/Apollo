// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/queue_panel.hpp"

#include <QStringList>
#include <algorithm>
#include <cmath>
#include <vector>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/player/player_text.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Sizes from player/Player QueuePanel and QueueRow, in logical pixels.
constexpr double HEADER_X = 20;
constexpr double HEADER_TOP = 22;
constexpr double HEADER_BOTTOM = 12;
constexpr double CARD_MARGIN = 12;
constexpr double CARD_PAD = 10;
constexpr double CARD_RADIUS = 12;
constexpr double CARD_ALPHA = 0.08;
constexpr double CARD_COVER = 56;
constexpr double CARD_COVER_RADIUS = 7;
constexpr double CARD_GAP = 12;
constexpr double CARD_BELOW = 8;
constexpr double MARK = 14;
constexpr double MARK_GAP = 7;
constexpr double EMPTY_PAD = 20;
constexpr double LIST_GUTTER = 12;
constexpr double LIST_BOTTOM = 16;

constexpr double ROW_PAD = 6;
constexpr double ROW_COVER = 40;
constexpr double ROW_COVER_RADIUS = 5;
constexpr double ROW_GAP = 10;
constexpr double DURATION_GAP = 8;
constexpr double TILE_GAP = 8;
constexpr double TILE_RADIUS = 18;

QString qs(const std::string& s) { return QString::fromStdString(s); }
QString qs(const std::optional<std::string>& s) { return s ? qs(*s) : QString(); }

QFont weighted(QFont font, QFont::Weight weight) {
    font.setWeight(weight);
    return font;
}

/// Text at its own height with its top at `y`, `width` wide (it elides past that).
void placeText(Text* text, double x, double y, double width) {
    text->setPosition(QPointF(std::round(x), std::round(y)));
    text->setSize(QSizeF(std::max(0.0, width), text->implicitHeight()));
}

/// Rows with a gap between them (LazyColumn's spacedBy), none after the last.
class QueueList : public VirtualList {
public:
    using VirtualList::VirtualList;

    void setGap(double gap) {
        if (gap == gap_) return;
        gap_ = gap;
        polish();
    }

protected:
    double itemsHeight() const override {
        return count() * rowHeight() + std::max(0, count() - 1) * gap_;
    }
    virtual_layout::Range itemsIn(double top, double bottom, int overscan) const override {
        return virtual_layout::rows(top, bottom, rowHeight() + gap_, count(), overscan);
    }
    QRectF itemRect(int index) const override {
        return {0, index * (rowHeight() + gap_), content()->width(), rowHeight()};
    }

private:
    double gap_ = 0;
};

}  // namespace

namespace queue {

int firstUpcoming(const services::PlayerState& state) { return std::max(state.index, 0) + 1; }

int upcomingCount(const services::PlayerState& state) {
    return std::max(0, static_cast<int>(state.queue.size()) - firstUpcoming(state));
}

QString remaining(const services::PlayerState& state) {
    long long seconds = 0;
    for (std::size_t i = static_cast<std::size_t>(std::max(state.index, 0)); i < state.queue.size(); ++i) {
        seconds += state.queue[i].durationSec.value_or(0);
    }
    // the old app's Int division truncates towards zero, as C++'s does.
    seconds -= state.positionMs / 1000;
    const long long minutes = (std::max(seconds, 0LL) + 59) / 60;
    if (minutes >= 60) return QStringLiteral("%1 h %2 min").arg(minutes / 60).arg(minutes % 60);
    return QStringLiteral("%1 min").arg(minutes);
}

QString subtitle(const services::PlayerState& state) {
    QStringList parts;
    if (state.mixSeed) parts << QStringLiteral("Mix from %1").arg(qs(*state.mixSeed));
    if (const int count = upcomingCount(state); count > 0) {
        parts << QStringLiteral("%1 songs · %2").arg(count).arg(remaining(state));
    }
    return parts.join(QStringLiteral(" · "));
}

}  // namespace queue

QueueRow::QueueRow(UiContext& ui, QQuickItem* parent) : ContextPressable(parent), ui_(ui) {
    hover_ = new HoverBackground(this, 8);
    cover_ = new CoverImage(ui.covers, this);
    cover_->setRadius(ROW_COVER_RADIUS);
    cover_->setSize(QSizeF(ROW_COVER, ROW_COVER));
    title_ = new Text(QString(), type::body(), colors::OnBg, this);
    artist_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    duration_ = new Text(QString(), type::num(), colors::OnBgMuted, this);
}

void QueueRow::setSong(const Song& song, int queueIndex) {
    song_ = song;
    queueIndex_ = queueIndex;
    cover_->setCover(qs(song.coverArt));
    title_->setText(qs(song.title));
    artist_->setText(qs(song.artist));
    duration_->setText(song.durationSec ? player::formatTime(*song.durationSec * 1000LL) : QString());
    layout();
}

void QueueRow::setTile(bool tile) {
    if (tile == tile_) return;
    tile_ = tile;
    // Made the first time it's needed: the queue drawer never shows tiles.
    if (tile && !glass_) {
        glass_ = new Glass(ui_.chrome, ui_.glass, GlassKind::Card, TILE_RADIUS, this);
        glass_->setZ(-2);
    }
    if (glass_) glass_->setVisible(tile);
    layout();
}

void QueueRow::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void QueueRow::layout() {
    // On a tile the row is inset; the glass fills the whole item.
    const double inset = tile_ ? TILE_PAD : 0;
    const QRectF row(inset, inset, std::max(0.0, width() - 2 * inset), std::max(0.0, height() - 2 * inset));
    if (glass_) glass_->setSize(size());
    hover_->setPosition(row.topLeft());
    hover_->setSize(row.size());
    cover_->setPosition(QPointF(row.x() + ROW_PAD, row.y() + ROW_PAD));
    const double textX = row.x() + ROW_PAD + ROW_COVER + ROW_GAP;
    const double durationW = duration_->text().isEmpty() ? 0 : duration_->implicitWidth();
    const double durationX = row.right() - ROW_PAD - durationW;
    const double textW = (durationW > 0 ? durationX - DURATION_GAP : row.right() - ROW_PAD) - textX;
    const double textH = title_->implicitHeight() + artist_->implicitHeight();
    const double top = row.y() + (row.height() - textH) / 2;
    placeText(title_, textX, top, textW);
    placeText(artist_, textX, top + title_->implicitHeight(), textW);
    placeText(duration_, durationX, row.y() + (row.height() - duration_->implicitHeight()) / 2, durationW);
}

QueuePanel::QueuePanel(UiContext& ui, services::PlayerActions& player, bool showCurrent, QQuickItem* parent)
    : QQuickItem(parent), ui_(ui), player_(player), showCurrent_(showCurrent) {
    title_ = new Text(QStringLiteral("Up next"), type::title(), colors::OnBg, this);
    subtitle_ = new Text(QString(), type::detail(), colors::OnTintMuted, this);

    card_ = new RoundedRect(this);
    card_->setColor(colors::white(CARD_ALPHA));
    card_->setRadius(CARD_RADIUS);
    cardCover_ = new CoverImage(ui.covers, card_);
    cardCover_->setRadius(CARD_COVER_RADIUS);
    cardCover_->setPosition(QPointF(CARD_PAD, CARD_PAD));
    cardCover_->setSize(QSizeF(CARD_COVER, CARD_COVER));
    // the old app spins a 14 px disc here; the equalizer mark the song lists use stands in for it.
    cardMark_ = new Icon(QStringLiteral("equalizer"), colors::OnTintMuted, MARK, card_);
    cardLabel_ = new Text(QStringLiteral("Now playing"), type::label(), colors::OnTintMuted, card_);
    cardTitle_ = new Text(QString(), weighted(type::body(), QFont::DemiBold), colors::OnBg, card_);
    cardArtist_ = new Text(QString(), type::detail(), colors::OnTintMuted, card_);

    // the old UI toolkit wraps the hint over two lines; Text is one line, so it is split where it reads naturally.
    empty_[0] = new Text(QStringLiteral("Nothing queued. Start a mix from any"), type::detail(), colors::OnBgMuted, this);
    empty_[1] = new Text(QStringLiteral("song, album or artist."), type::detail(), colors::OnBgMuted, this);

    list_ = new QueueList(this);
    list_->setRowHeight(QueueRow::HEIGHT);
    list_->setGutter(LIST_GUTTER);
    list_->setPadding(0, LIST_BOTTOM);
    list_->setDelegate(
        [this](QQuickItem* parent) -> QQuickItem* {
            auto* row = new QueueRow(ui_, parent);
            connect(row, &Pressable::clicked, this, [this, row] { player_.jumpTo(row->queueIndex()); });
            connect(row, &ContextPressable::contextRequested, this, [this, row](QPointF at) {
                const Song song = row->song();
                std::vector<MenuEntry> entries{MenuEntry{QStringLiteral("shuffle"), QStringLiteral("Instant mix"), [this, song] {
                    player_.mixFrom(song.id, SeedType::Track, song.title);
                }}};
                ContextMenu::open(ui_, row, at, std::move(entries));
            });
            return row;
        },
        [this](QQuickItem* item, int i) {
            const int index = queue::firstUpcoming(state_) + i;
            auto* row = static_cast<QueueRow*>(item);
            row->setTile(tiles_);
            row->setSong(state_.queue[static_cast<std::size_t>(index)], index);
        });

    connect(&player_, &services::PlayerActions::stateChanged, this, &QueuePanel::onState);
    onState();
}

void QueuePanel::scrollToCurrent(bool animated) { list_->scrollTo(0, animated); }

void QueuePanel::setTiles(bool tiles) {
    if (tiles == tiles_) return;
    tiles_ = tiles;
    list_->setRowHeight(tiles ? QueueRow::TILE_HEIGHT : QueueRow::HEIGHT);
    static_cast<QueueList*>(list_)->setGap(tiles ? TILE_GAP : 0);
    list_->refresh();
}

void QueuePanel::onState() {
    const services::PlayerState next = player_.state();
    const bool moved = next.index != state_.index;
    state_ = next;

    const QString sub = queue::subtitle(state_);
    subtitle_->setText(sub);
    subtitle_->setVisible(!sub.isEmpty());

    const Song* current = state_.current();
    card_->setVisible(showCurrent_ && current);
    if (current) {
        cardCover_->setCover(qs(current->coverArt));
        cardTitle_->setText(qs(current->title));
        cardArtist_->setText(qs(current->artist));
    }

    const int upcoming = queue::upcomingCount(state_);
    for (Text* line : empty_) line->setVisible(upcoming == 0);
    list_->setVisible(upcoming > 0);
    list_->setCount(upcoming);
    // A new current song brings the list back to the top, where the songs after it are (the old app animates this only
    // when scrolled away; scrollTo does nothing when already there).
    if (moved) scrollToCurrent(true);
    polish();
}

void QueuePanel::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

void QueuePanel::updatePolish() {
    const double w = width();
    const double textW = w - 2 * HEADER_X;
    double y = HEADER_TOP;
    placeText(title_, HEADER_X, y, textW);
    y += title_->implicitHeight();
    // Layout goes by the state, not isVisible(): that is false for every child while the panel itself is hidden.
    if (!subtitle_->text().isEmpty()) {
        placeText(subtitle_, HEADER_X, y, textW);
        y += subtitle_->implicitHeight();
    }
    y += HEADER_BOTTOM;

    if (showCurrent_ && state_.current()) {
        const double cardH = CARD_COVER + 2 * CARD_PAD;
        const double cardW = w - 2 * CARD_MARGIN;
        card_->setPosition(QPointF(CARD_MARGIN, std::round(y)));
        card_->setSize(QSizeF(cardW, cardH));
        const double x = CARD_PAD + CARD_COVER + CARD_GAP;
        const double colW = cardW - x - CARD_PAD;
        const double labelH = std::max(MARK, cardLabel_->implicitHeight());
        const double colH = labelH + cardTitle_->implicitHeight() + cardArtist_->implicitHeight();
        double cy = (cardH - colH) / 2;
        cardMark_->setPosition(QPointF(x, std::round(cy + (labelH - MARK) / 2)));
        cardMark_->setSize(QSizeF(MARK, MARK));
        placeText(cardLabel_, x + MARK + MARK_GAP, cy + (labelH - cardLabel_->implicitHeight()) / 2,
                  colW - MARK - MARK_GAP);
        cy += labelH;
        placeText(cardTitle_, x, cy, colW);
        placeText(cardArtist_, x, cy + cardTitle_->implicitHeight(), colW);
        y += cardH + CARD_BELOW;
    }

    placeText(empty_[0], EMPTY_PAD, y + EMPTY_PAD, w - 2 * EMPTY_PAD);
    placeText(empty_[1], EMPTY_PAD, y + EMPTY_PAD + empty_[0]->implicitHeight(), w - 2 * EMPTY_PAD);

    list_->setPosition(QPointF(0, std::round(y)));
    list_->setSize(QSizeF(w, std::max(0.0, height() - std::round(y))));
}

}  // namespace apollo::ui
