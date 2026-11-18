// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/playlist_parts.hpp"

#include <QFontMetricsF>
#include <algorithm>
#include <cmath>
#include <random>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/case_geometry.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/pages.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

// CollectionPages GlassHeader: Row(padding(horizontal = 14, vertical = 14)), title display at 30 sp.
constexpr double HEADER_PAD = 14;
constexpr double HEADER_TITLE_SIZE = 30;

// CollectionPages PlaylistsScreen card: glassCard(22) with 16 padding, the case as wide as the card's inside at
// CASE_W : CASE_H, 12 between the case and the name.
constexpr double CARD_RADIUS = 22;
constexpr double CARD_PAD = 16;
constexpr double CARD_TEXT_GAP = 12;

double caseHeight(double width) { return width * cd::CASE_H / cd::CASE_W; }

QFont headerTitleFont() {
    QFont font = type::display();
    font.setPointSizeF(HEADER_TITLE_SIZE * 0.75);  // px to pt, as theme.cpp
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * HEADER_TITLE_SIZE);
    return font;
}

}  // namespace

// --- CollectionHeader ---

CollectionHeader::CollectionHeader(const QString& title, QQuickItem* parent) : QQuickItem(parent) {
    title_ = new Text(title, headerTitleFont(), colors::OnBg, this);
    detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    layout();
}

void CollectionHeader::setDetail(const QString& detail) {
    detail_->setText(detail);
    layout();
}

void CollectionHeader::setTrailing(std::vector<Trailing> items) {
    trailing_ = std::move(items);
    for (QQuickItem* child : childItems()) {
        if (child == title_ || child == detail_) continue;
        const bool listed = std::ranges::any_of(trailing_, [child](const Trailing& t) { return t.item == child; });
        child->setVisible(listed);
    }
    layout();
}

void CollectionHeader::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) layout();
}

void CollectionHeader::layout() {
    // The controls take what they need from the right; the title column gets the rest (Modifier.weight(1f)).
    double controlsW = 0;
    double controlsH = 0;
    for (const Trailing& t : trailing_) {
        controlsW += t.item->implicitWidth() + t.gapAfter;
        controlsH = std::max(controlsH, t.item->implicitHeight());
    }
    const bool hasDetail = !detail_->text().isEmpty();
    detail_->setVisible(hasDetail);
    const double textH = title_->implicitHeight() + (hasDetail ? detail_->implicitHeight() : 0);
    const double rowH = std::max(textH, controlsH);
    const double mid = HEADER_PAD + rowH / 2;

    const double textW = std::max(0.0, width() - 2 * HEADER_PAD - controlsW);
    title_->setPosition(QPointF(HEADER_PAD, mid - textH / 2));
    title_->setWidth(textW);
    detail_->setPosition(QPointF(HEADER_PAD, mid - textH / 2 + title_->implicitHeight()));
    detail_->setWidth(textW);

    double x = width() - HEADER_PAD - controlsW;
    for (const Trailing& t : trailing_) {
        t.item->setPosition(QPointF(x, std::round(mid - t.item->implicitHeight() / 2)));
        x += t.item->implicitWidth() + t.gapAfter;
    }
    setImplicitHeight(std::ceil(rowH + 2 * HEADER_PAD));
}

bool placeHeader(PageEnv& env, Page* page, CollectionHeader* header) {
    if (env.shell) {
        env.shell->claimHeader(page, header);
        return false;
    }
    // setParentItem only places it; setParent makes the page own (and delete) it.
    header->setParentItem(page);
    header->setParent(page);
    header->setZ(1);
    auto fit = [page, header] { header->setWidth(page->width()); };
    QObject::connect(page, &QQuickItem::widthChanged, header, fit);
    fit();
    return true;
}

double ownHeaderHeight(const CollectionHeader* header, bool own) { return own && header ? header->implicitHeight() : 0; }

// --- PageNote ---

PageNote::PageNote(QQuickItem* parent) : QQuickItem(parent) {
    text_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    setVisible(false);
    if (parent) {
        connect(parent, &QQuickItem::widthChanged, this, [this] { place(top_, bottom_); });
        connect(parent, &QQuickItem::heightChanged, this, [this] { place(top_, bottom_); });
    }
}

void PageNote::show(const QString& text) {
    text_->setText(text);
    setVisible(!text.isEmpty());
    place(top_, bottom_);
}

const QString& PageNote::text() const { return text_->text(); }

void PageNote::place(double top, double bottom) {
    top_ = top;
    bottom_ = bottom;
    if (!parentItem()) return;
    const double areaW = parentItem()->width();
    const double areaH = std::max(0.0, parentItem()->height() - top - bottom);
    const double w = std::min(text_->implicitWidth(), std::max(0.0, areaW - 2 * metrics::GUTTER));
    text_->setWidth(w);
    setPosition(QPointF(std::round((areaW - w) / 2), std::round(top + (areaH - text_->implicitHeight()) / 2)));
    setSize(QSizeF(w, text_->implicitHeight()));
}

void fadeIn(QQuickItem* content, Tween*& tween) {
    if (!tween) {
        tween = new Tween(0, [content](double v) { content->setOpacity(v); }, content);
        content->setOpacity(0);
    }
    if (tween->target() < 1) tween->to(1, motion::MOVE);
}

QString songsAndLength(int count, int seconds) {
    return QStringLiteral("%1 songs · %2").arg(count).arg(formatDuration(seconds));
}

// --- PlaylistCard ---

Album playlistCase(const Playlist& playlist) {
    return Album{.id = playlist.id, .name = playlist.name, .artist = playlist.owner, .coverArt = playlist.coverArt,
                 .songCount = playlist.songCount};
}

PlaylistCard::PlaylistCard(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
    glass_ = new Glass(ui.ambient, ui.glass, GlassKind::Card, CARD_RADIUS, this);
    new HoverBackground(this, CARD_RADIUS);
    case_ = new cd::JewelCase(ui, this);
    case_->setSpine(cd::JewelCase::Spine::Hidden);
    name_ = new Text(QString(), type::body(), colors::OnBg, this);
    detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
}

void PlaylistCard::setPlaylist(const Playlist& playlist) {
    playlist_ = playlist;
    case_->setAlbum(playlistCase(playlist));
    name_->setText(QString::fromStdString(playlist.name));
    detail_->setText(songsAndLength(playlist.songCount, playlist.durationSec));
}

double PlaylistCard::heightFor(double width) {
    const double inner = std::max(0.0, width - 2 * CARD_PAD);
    return CARD_PAD + caseHeight(inner) + CARD_TEXT_GAP + lineHeight(type::body()) + lineHeight(type::detail()) + CARD_PAD;
}

void PlaylistCard::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void PlaylistCard::layout() {
    glass_->setSize(size());
    const double inner = std::max(0.0, width() - 2 * CARD_PAD);
    const double caseH = caseHeight(inner);
    case_->setPosition(QPointF(CARD_PAD, CARD_PAD));
    case_->setSize(QSizeF(inner, caseH));
    const double textY = CARD_PAD + caseH + CARD_TEXT_GAP;
    name_->setPosition(QPointF(CARD_PAD, textY));
    name_->setWidth(inner);
    detail_->setPosition(QPointF(CARD_PAD, textY + lineHeight(type::body())));
    detail_->setWidth(inner);
}

// --- Playing ---

std::string playingSongId(const PageEnv& env) {
    const services::PlayerState state = env.player.state();
    const Song* song = state.current();
    return song ? song->id : std::string();
}

void playSongs(PageEnv& env, const std::vector<Song>& songs, int index, bool shuffle) {
    if (songs.empty()) return;
    if (!shuffle) {
        env.player.playQueue(songs, std::clamp(index, 0, static_cast<int>(songs.size()) - 1));
        return;
    }
    std::vector<Song> mixed = songs;
    std::ranges::shuffle(mixed, std::mt19937{std::random_device{}()});
    env.player.playQueue(mixed, 0);
}

std::vector<MenuEntry> playlistMenu(PageEnv& env, const Playlist& playlist) {
    // Each entry loads the playlist's songs (from memory once loaded) and then does its thing with them.
    auto withSongs = [&env, id = QString::fromStdString(playlist.id)](std::function<void(const std::vector<Song>&)> use) {
        return [&env, id, use = std::move(use)] {
            env.library.playlist(
                id, nullptr, [use](const PlaylistWithSongs& list) { use(list.songs); },
                [&env](const QString& message) {
                    if (env.notice) env.notice(QStringLiteral("Couldn't load the playlist: ") + message);
                });
        };
    };
    return {
        {QStringLiteral("play_arrow"), QStringLiteral("Play"),
         withSongs([&env](const std::vector<Song>& songs) { playSongs(env, songs, 0); })},
        {QStringLiteral("shuffle"), QStringLiteral("Shuffle"),
         withSongs([&env](const std::vector<Song>& songs) { playSongs(env, songs, 0, true); })},
        {QStringLiteral("playlist_play"), QStringLiteral("Play next"),
         withSongs([&env](const std::vector<Song>& songs) { env.player.playNext(songs); })},
        {QStringLiteral("add_to_queue"), QStringLiteral("Add to queue"),
         withSongs([&env](const std::vector<Song>& songs) { env.player.enqueue(songs); })},
    };
}

}  // namespace apollo::ui
