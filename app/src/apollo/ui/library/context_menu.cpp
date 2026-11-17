// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/library/context_menu.hpp"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <algorithm>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {
constexpr double PANEL_RADIUS = 14;
constexpr double PANEL_PAD = 6;
constexpr double ROW_HEIGHT = 36;
constexpr double ROW_PAD_X = 12;
constexpr double ICON = 18;
constexpr double ICON_GAP = 12;
constexpr double MIN_WIDTH = 180;
/// Kept clear between the menu and the window edge.
constexpr double EDGE = 8;

class MenuRow : public Pressable {
public:
    MenuRow(const MenuEntry& entry, QQuickItem* parent) : Pressable(parent) {
        new HoverBackground(this, 8);
        double x = ROW_PAD_X;
        if (!entry.icon.isEmpty()) {
            auto* icon = new Icon(entry.icon, colors::OnBgMuted, ICON, this);
            icon->setPosition(QPointF(x, (ROW_HEIGHT - ICON) / 2));
        }
        x += ICON + ICON_GAP;
        label = new Text(entry.label, type::body(), colors::OnBg, this);
        label->setPosition(QPointF(x, (ROW_HEIGHT - label->implicitHeight()) / 2));
        setImplicitSize(x + label->implicitWidth() + ROW_PAD_X, ROW_HEIGHT);
    }
    Text* label;
};

QString qs(const std::string& s) { return QString::fromStdString(s); }
}  // namespace

ContextMenu* ContextMenu::open(UiContext& ui, QQuickItem* anchor, QPointF scenePos, std::vector<MenuEntry> entries) {
    if (!anchor || !anchor->window() || entries.empty()) return nullptr;
    return new ContextMenu(ui, anchor->window()->contentItem(), scenePos, std::move(entries));
}

ContextMenu::ContextMenu(UiContext& ui, QQuickItem* root, QPointF scenePos, std::vector<MenuEntry> entries)
    : QQuickItem(root) {
    setZ(1000);
    setSize(root->size());
    setAcceptedMouseButtons(Qt::AllButtons);
    setFlag(ItemIsFocusScope);

    panel_ = new Glass(ui.chrome, ui.glass, GlassKind::DensePanel, PANEL_RADIUS, this);
    double width = MIN_WIDTH;
    std::vector<MenuRow*> rows;
    for (const MenuEntry& entry : entries) {
        auto* row = new MenuRow(entry, panel_);
        width = std::max(width, row->implicitWidth());
        connect(row, &Pressable::clicked, this, [this, action = entry.action] {
            close();
            if (action) action();
        });
        rows.push_back(row);
    }
    double y = PANEL_PAD;
    for (MenuRow* row : rows) {
        row->setPosition(QPointF(PANEL_PAD, y));
        row->setSize(QSizeF(width, ROW_HEIGHT));
        y += ROW_HEIGHT;
    }
    const QSizeF size(width + PANEL_PAD * 2, y + PANEL_PAD);
    // Open toward the room there is: left of the pointer near the right edge, above it near the bottom.
    QPointF at = scenePos;
    if (at.x() + size.width() > root->width() - EDGE) at.rx() = scenePos.x() - size.width();
    if (at.y() + size.height() > root->height() - EDGE) at.ry() = scenePos.y() - size.height();
    at.rx() = std::clamp(at.x(), EDGE, std::max(EDGE, root->width() - EDGE - size.width()));
    at.ry() = std::clamp(at.y(), EDGE, std::max(EDGE, root->height() - EDGE - size.height()));
    panel_->setPosition(at);
    panel_->setSize(size);

    setOpacity(0);
    shown_ = new Tween(0, [this](double v) {
        setOpacity(v);
        if (closing_ && v <= 0) deleteLater();
    }, this);
    shown_->to(1, motion::QUICK);
    forceActiveFocus(Qt::PopupFocusReason);
}

QRectF ContextMenu::panelRect() const { return QRectF(panel_->position(), panel_->size()); }

void ContextMenu::close() {
    if (closing_) return;
    closing_ = true;
    setEnabled(false);
    emit closed();
    shown_->to(0, motion::FADE_OUT_FAST);
}

void ContextMenu::mousePressEvent(QMouseEvent* event) {
    // Rows take their own presses; anything reaching here is outside the panel or between rows.
    if (!panelRect().contains(event->position())) close();
    event->accept();
}

void ContextMenu::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        close();
        event->accept();
        return;
    }
    QQuickItem::keyPressEvent(event);
}

namespace menus {

namespace {
MenuEntry favourite(PageEnv& env, const std::string& id, bool loaded, StarTargets targets) {
    const bool starred = env.library.isStarred(id, loaded);
    return {starred ? QStringLiteral("favorite") : QStringLiteral("favorite_border"),
            starred ? QStringLiteral("Remove from favourites") : QStringLiteral("Add to favourites"),
            [&env, targets = std::move(targets), starred] { env.library.setStarred(targets, !starred); }};
}

/// Runs `use` with the album's songs once they are loaded (from memory if they already are).
void withAlbumSongs(PageEnv& env, const std::string& albumId, std::function<void(const std::vector<Song>&)> use) {
    env.library.album(
        qs(albumId), nullptr, [use = std::move(use)](const AlbumWithSongs& album) { use(album.songs); },
        [&env](const QString& message) { env.notice(QStringLiteral("Couldn't load the album: ") + message); });
}
}  // namespace

std::vector<MenuEntry> forSong(PageEnv& env, const Song& song) {
    std::vector<MenuEntry> entries{
        {QStringLiteral("shuffle"), QStringLiteral("Instant mix"),
         [&env, song] { env.player.mixFrom(song.id, SeedType::Track, song.title); }},
        {QStringLiteral("playlist_play"), QStringLiteral("Play next"), [&env, song] { env.player.playNext({song}); }},
        {QStringLiteral("add_to_queue"), QStringLiteral("Add to queue"), [&env, song] { env.player.enqueue({song}); }},
    };
    if (song.albumId) {
        entries.push_back({QStringLiteral("album"), QStringLiteral("Go to album"),
                           [&env, id = *song.albumId] { env.open(Dest{Dest::Kind::Album, qs(id)}); }});
    }
    if (song.artistId) {
        entries.push_back({QStringLiteral("person"), QStringLiteral("Go to artist"),
                           [&env, id = *song.artistId] { env.open(Dest{Dest::Kind::Artist, qs(id)}); }});
    }
    entries.push_back(favourite(env, song.id, song.starred, StarTargets{.songIds = {song.id}}));
    return entries;
}

std::vector<MenuEntry> forAlbum(PageEnv& env, const Album& album) {
    std::vector<MenuEntry> entries{
        {QStringLiteral("shuffle"), QStringLiteral("Instant mix"),
         [&env, album] { env.player.mixFrom(album.id, SeedType::Album, album.name); }},
        {QStringLiteral("playlist_play"), QStringLiteral("Play next"),
         [&env, id = album.id] { withAlbumSongs(env, id, [&env](const std::vector<Song>& songs) { env.player.playNext(songs); }); }},
        {QStringLiteral("add_to_queue"), QStringLiteral("Add to queue"),
         [&env, id = album.id] { withAlbumSongs(env, id, [&env](const std::vector<Song>& songs) { env.player.enqueue(songs); }); }},
    };
    if (album.artistId) {
        entries.push_back({QStringLiteral("person"), QStringLiteral("Go to artist"),
                           [&env, id = *album.artistId] { env.open(Dest{Dest::Kind::Artist, qs(id)}); }});
    }
    entries.push_back(favourite(env, album.id, album.starred, StarTargets{.albumIds = {album.id}}));
    return entries;
}

std::vector<MenuEntry> forArtist(PageEnv& env, const Artist& artist) {
    return {
        {QStringLiteral("shuffle"), QStringLiteral("Instant mix"),
         [&env, artist] { env.player.mixFrom(artist.id, SeedType::Artist, artist.name); }},
        favourite(env, artist.id, artist.starred, StarTargets{.artistIds = {artist.id}}),
    };
}

}  // namespace menus

void playAlbum(PageEnv& env, const std::string& albumId) {
    menus::withAlbumSongs(env, albumId, [&env](const std::vector<Song>& songs) {
        if (!songs.empty()) env.player.playQueue(songs, 0);
    });
}

}  // namespace apollo::ui
