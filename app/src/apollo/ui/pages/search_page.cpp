// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/search_page.hpp"

#include <QKeyEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/artist_case_tile.hpp"
#include "apollo/ui/pages/artists_page.hpp"
#include "apollo/ui/pages/collection_song_tile.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_view.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// BrowsePages SearchScreen numbers.
constexpr double BAR_PAD_X = 18;
constexpr double BAR_PAD_Y = 14;
constexpr double BAR_ICON = 24;
constexpr double BAR_ICON_GAP = 14;
constexpr double CLEAR_SIZE = 30;
constexpr double CLEAR_ICON = 18;
constexpr double CLEAR_GAP = 8;
constexpr double TOP_GAP = 8;
constexpr double MESSAGE_X = 28;
constexpr double MESSAGE_TOP = 12;
constexpr double SIDE = 16;
constexpr double INSET = 12;  // section titles, rows and grid sit this far in from the list's edge
constexpr double BOTTOM_GAP = 40;
constexpr double STRIP_TILE = 168;  // artists and albums in a sideways row, each this wide
constexpr double ARTIST_GAP = 12;
constexpr double ALBUM_GAP = 20;
constexpr double SONG_GAP = 10;
// A the old UI toolkit lazy row clips only along its scroll direction; across it, it leaves room for shadows and lifts
// (the old UI toolkit's MaxSupportedElevation).
constexpr double STRIP_BLEED = 30;
constexpr SpringSpec STRIP_GLIDE{1.0, 260};  // as ScrollView's wheel glide

QString qs(const std::string& text) { return QString::fromStdString(text); }

/// Song tiles in as many columns as fit `width` (the old app's chunked rows of TILE_MIN), row by row from `top`.
/// Returns the y just below the last row.
double placeSongs(const std::vector<SongTile*>& tiles, double top, double width) {
    if (tiles.empty()) return top;
    const virtual_layout::Grid g = virtual_layout::grid(width, SongTile::MIN_WIDTH, SONG_GAP, SONG_GAP, &SongTile::heightFor);
    for (size_t i = 0; i < tiles.size(); ++i) {
        const int column = static_cast<int>(i) % g.columns;
        const int row = static_cast<int>(i) / g.columns;
        tiles[i]->setPosition(QPointF(INSET + column * (g.tileWidth + SONG_GAP), top + row * g.stride));
        tiles[i]->setSize(QSizeF(g.tileWidth, g.tileHeight));
    }
    const int rows = (static_cast<int>(tiles.size()) + g.columns - 1) / g.columns;
    return top + rows * g.stride - SONG_GAP;
}

}  // namespace

/// One line of fixed-width tiles that scrolls sideways (BrowsePages's LazyRow): a touchpad's sideways swipe or
/// Shift with the wheel moves it; a plain wheel goes on to the page. It clips left and right only, reaching
/// STRIP_BLEED above and below the tiles so a lifted case or a card's shadow isn't cut.
class SearchStrip : public QQuickItem {
public:
    explicit SearchStrip(QQuickItem* parent)
        : QQuickItem(parent), row_(new QQuickItem(this)),
          glide_(new Spring(0, STRIP_GLIDE, [this](double x) { setOffset(x); }, this)) {
        setClip(true);
    }

    /// Moves `tile` (made with the strip as its parent) into the sliding line.
    void add(QQuickItem* tile) {
        tile->setParentItem(row_);
        tiles_.push_back(tile);
    }

    /// Lays the tiles `tileWidth` × `tileHeight` with `gap` between, the line `width` wide with its top at `top`.
    void place(double top, double width, double tileWidth, double tileHeight, double gap) {
        setPosition(QPointF(0, top - STRIP_BLEED));
        setSize(QSizeF(width, tileHeight + 2 * STRIP_BLEED));
        for (size_t i = 0; i < tiles_.size(); ++i) {
            tiles_[i]->setPosition(QPointF(INSET + static_cast<double>(i) * (tileWidth + gap), 0));
            tiles_[i]->setSize(QSizeF(tileWidth, tileHeight));
        }
        const auto n = static_cast<double>(tiles_.size());
        rowWidth_ = n > 0 ? 2 * INSET + n * tileWidth + (n - 1) * gap : 0;
        row_->setSize(QSizeF(rowWidth_, tileHeight));
        glide_->jump(std::clamp(glide_->target(), 0.0, maxOffset()));
        setOffset(offset_);
    }

    double offset() const { return offset_; }
    double maxOffset() const { return std::max(0.0, rowWidth_ - width()); }

protected:
    void wheelEvent(QWheelEvent* event) override {
        const QPoint pixels = event->pixelDelta();
        if (!pixels.isNull() && event->phase() != Qt::NoScrollPhase && pixels.x() != 0) {
            glide_->jump(std::clamp(offset_ - pixels.x(), 0.0, maxOffset()));
            event->accept();
            return;
        }
        QPoint angle = event->angleDelta();
        if (event->modifiers() & Qt::ShiftModifier && angle.x() == 0) angle = QPoint(angle.y(), 0);
        const double notches = angle.x() / 120.0;
        if (notches == 0 || maxOffset() == 0) {
            event->ignore();
            return;
        }
        // Whole notches a full step, fractions half weight, from wherever a glide is heading (as ScrollView).
        const double distance = std::abs(notches) >= 1 ? notches * ScrollView::WHEEL_STEP : notches * ScrollView::WHEEL_STEP * 0.5;
        const double from = glide_->state() == QAbstractAnimation::Running ? glide_->target() : offset_;
        glide_->to(std::clamp(from - distance, 0.0, maxOffset()));
        event->accept();
    }

private:
    void setOffset(double x) {
        offset_ = std::clamp(x, 0.0, maxOffset());
        row_->setPosition(QPointF(-offset_, STRIP_BLEED));
    }

    QQuickItem* row_;
    Spring* glide_;
    std::vector<QQuickItem*> tiles_;
    double rowWidth_ = 0;
    double offset_ = 0;
};

/// The query row on the glass header: search icon, the field, and a clear button while there is text. Escape in
/// the field clears it; with nothing to clear, the key goes on to the shell.
class SearchBar : public QQuickItem {
public:
    SearchBar(UiContext& ui, std::function<bool()> escape, QQuickItem* parent = nullptr)
        : QQuickItem(parent), escape_(std::move(escape)) {
        setObjectName(QStringLiteral("searchBar"));
        icon_ = new Icon(QStringLiteral("search"), colors::OnBgMuted, BAR_ICON, this);
        field = new TextField(ui, QStringLiteral("Songs, albums, artists"), false, this);
        field->setObjectName(QStringLiteral("searchField"));
        field->setBare(type::title());
        clear = new IconButton(ui, QStringLiteral("close"), QStringLiteral("Clear"), this, CLEAR_SIZE, CLEAR_ICON);
        clear->setTint(colors::OnBgMuted);
        clear->setVisible(false);
        setImplicitHeight(BAR_PAD_Y * 2 + field->implicitHeight());
    }

    TextField* field;
    IconButton* clear;

protected:
    void keyPressEvent(QKeyEvent* event) override {
        // Keys the field didn't use come up here on their way to the shell.
        event->setAccepted(event->key() == Qt::Key_Escape && escape_());
    }

    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        const double mid = next.height() / 2;
        icon_->setPosition(QPointF(BAR_PAD_X, mid - BAR_ICON / 2));
        const double x = BAR_PAD_X + BAR_ICON + BAR_ICON_GAP;
        // The clear button's room is kept even while it is hidden, so the field doesn't change width as you type.
        const double right = next.width() - BAR_PAD_X - CLEAR_SIZE - CLEAR_GAP;
        field->setPosition(QPointF(x, mid - field->implicitHeight() / 2));
        field->setSize(QSizeF(std::max(0.0, right - x), field->implicitHeight()));
        clear->setPosition(QPointF(next.width() - BAR_PAD_X - CLEAR_SIZE, mid - CLEAR_SIZE / 2));
    }

private:
    std::function<bool()> escape_;
    Icon* icon_;
};

struct SearchPage::Cards {
    QQuickItem* root = nullptr;
    SectionTitle* artistsTitle = nullptr;
    SectionTitle* albumsTitle = nullptr;
    SectionTitle* songsTitle = nullptr;
    SearchStrip* artistsStrip = nullptr;
    SearchStrip* albumsStrip = nullptr;
    std::vector<SongTile*> songs;
};

SearchPage::SearchPage(PageEnv& env, QQuickItem* parent)
    : Page(parent), env_(env), results_(new ScrollView(this)), cards_(std::make_unique<Cards>()),
      message_(new Text(QString(), type::body(), colors::OnBgMuted, this)) {
    results_->setGutter(SIDE);
    debounce_.setSingleShot(true);
    debounce_.setInterval(DEBOUNCE_MS);
    connect(&debounce_, &QTimer::timeout, this, &SearchPage::search);
    connect(this, &Page::chromeChanged, this, &SearchPage::place);
    connect(&env_.player, &services::PlayerActions::stateChanged, this, &SearchPage::markPlaying);

    auto* bar = new SearchBar(env_.ui, [this] {
        if (query_.isEmpty()) return false;
        setQuery(QString());
        return true;
    });
    bar_ = bar;
    connect(bar->field, &TextField::edited, this, &SearchPage::edited);
    connect(bar->clear, &Pressable::clicked, this, [this] {
        setQuery(QString());
        if (bar_) bar_->field->focusField();
    });
    if (env_.shell) {
        env_.shell->claimHeader(this, bar);
    } else {
        bar->setParentItem(this);
        bar->setParent(this);
    }

    // The shell opens Search from "/" and Ctrl+F: whatever is typed next belongs in the field.
    QTimer::singleShot(50, this, &SearchPage::focusPrimary);
    show();
    place();
}

SearchPage::~SearchPage() = default;

void SearchPage::focusPrimary() {
    if (bar_) bar_->field->focusField();
}

bool SearchPage::pageKey(int key) { return results_->isVisible() && results_->scrollKey(key); }

void SearchPage::setQuery(const QString& query) {
    if (bar_ && bar_->field->text() != query) bar_->field->setText(query);
    edited(query);
}

void SearchPage::edited(const QString& text) {
    query_ = text;
    if (bar_) bar_->clear->setVisible(!text.isEmpty());
    if (text.trimmed().isEmpty()) {
        debounce_.stop();
        ++serial_;
        result_.reset();
        error_.clear();
        show();
        return;
    }
    // Each key restarts the wait; only a pause searches.
    debounce_.start();
}

void SearchPage::search() {
    const int mine = ++serial_;
    env_.library.search(
        query_, this,
        [this, mine](const SearchResult& result) {
            if (mine != serial_) return;
            result_ = result;
            error_.clear();
            show();
        },
        [this, mine](const QString& message) {
            if (mine != serial_) return;
            error_ = message;
            show();
        });
}

QString SearchPage::message() const {
    const bool empty = !result_ || (result_->artists.empty() && result_->albums.empty() && result_->songs.empty());
    if (!empty) return {};
    if (!error_.isEmpty()) return QStringLiteral("Search failed: ") + error_;
    if (!result_) return QStringLiteral("Type to search your library.");
    return QStringLiteral("Nothing for “%1”").arg(query_);
}

void SearchPage::show() {
    const QString text = message();
    message_->setText(text);
    message_->setVisible(!text.isEmpty());
    results_->setVisible(text.isEmpty());
    buildResults();
    place();
}

void SearchPage::buildResults() {
    if (cards_->root) {
        // Hidden and detached at once, deleted once the event that got us here is over.
        cards_->root->setVisible(false);
        cards_->root->setParentItem(nullptr);
        cards_->root->setParent(nullptr);
        cards_->root->deleteLater();
    }
    *cards_ = Cards{};
    if (!result_ || !message().isEmpty()) return;
    const SearchResult& r = *result_;
    auto* root = new QQuickItem(results_->content());
    cards_->root = root;

    if (!r.artists.empty()) {
        cards_->artistsTitle = new SectionTitle(QStringLiteral("Artists"), QString::number(r.artists.size()), root);
        cards_->artistsStrip = new SearchStrip(root);
        cards_->artistsStrip->setObjectName(QStringLiteral("artistsStrip"));
        for (const Artist& artist : r.artists) {
            auto* card = new ArtistCard(env_.ui, cards_->artistsStrip);
            card->setArtist(artist);
            card->setObjectName(QStringLiteral("artist:") + qs(artist.id));
            cards_->artistsStrip->add(card);
            connect(card, &Pressable::clicked, this, [this, id = artist.id] { env_.open(Dest{Dest::Kind::Artist, qs(id)}); });
            connect(card, &ContextPressable::contextRequested, this, [this, card](QPointF at) {
                ContextMenu::open(env_.ui, card, at, menus::forArtist(env_, card->artist()));
            });
        }
    }
    if (!r.albums.empty()) {
        cards_->albumsTitle = new SectionTitle(QStringLiteral("Albums"), QString::number(r.albums.size()), root);
        cards_->albumsStrip = new SearchStrip(root);
        cards_->albumsStrip->setObjectName(QStringLiteral("albumsStrip"));
        for (const Album& album : r.albums) {
            auto* tile = new AlbumCaseTile(env_.ui, cards_->albumsStrip);
            tile->setAlbum(album);
            tile->setObjectName(QStringLiteral("album:") + qs(album.id));
            cards_->albumsStrip->add(tile);
            connect(tile, &Pressable::clicked, this, [this, id = album.id] { env_.open(Dest{Dest::Kind::Album, qs(id)}); });
            connect(tile, &AlbumCaseTile::playClicked, this, [this, id = album.id] { playAlbum(env_, id); });
            connect(tile, &ContextPressable::contextRequested, this, [this, tile](QPointF at) {
                ContextMenu::open(env_.ui, tile, at, menus::forAlbum(env_, tile->album(), tile));
            });
        }
    }
    if (!r.songs.empty()) {
        cards_->songsTitle = new SectionTitle(QStringLiteral("Songs"), QString::number(r.songs.size()), root);
        for (size_t i = 0; i < r.songs.size(); ++i) {
            const Song& song = r.songs[i];
            auto* tile = new SongTile(env_.ui, root);
            tile->setSong(song, static_cast<int>(i) + 1);
            showMarks(env_, tile);
            followMarks(env_, tile);
            tile->setObjectName(QStringLiteral("song:") + qs(song.id));
            // The found songs become the queue, starting at this one (BrowsePages playQueue(r.songs, i)).
            connect(tile, &Pressable::clicked, this, [this, i] {
                if (result_ && i < result_->songs.size()) env_.player.playQueue(result_->songs, static_cast<int>(i));
            });
            connect(tile, &ContextPressable::contextRequested, this, [this, tile](QPointF at) {
                ContextMenu::open(env_.ui, tile, at, menus::forSong(env_, tile->song(), tile));
            });
            cards_->songs.push_back(tile);
        }
    }
    markPlaying();
    results_->scrollTo(0);
}

void SearchPage::layoutResults() {
    if (!cards_->root) {
        results_->setContentHeight(0);
        return;
    }
    const double width = std::max(0.0, results_->content()->width() - 2 * INSET);
    double y = 0;
    auto title = [&](SectionTitle* t) {
        t->setPosition(QPointF(INSET, y));
        t->setSize(QSizeF(t->implicitWidth(), t->implicitHeight()));
        y += t->implicitHeight();
    };
    auto strip = [&](SearchStrip* line, double tileHeight, double gap) {
        line->place(y, results_->content()->width(), STRIP_TILE, tileHeight, gap);
        y += tileHeight;
    };
    if (cards_->artistsTitle) {
        title(cards_->artistsTitle);
        strip(cards_->artistsStrip, ArtistCard::heightFor(STRIP_TILE), ARTIST_GAP);
    }
    if (cards_->albumsTitle) {
        title(cards_->albumsTitle);
        strip(cards_->albumsStrip, AlbumCaseTile::heightFor(STRIP_TILE), ALBUM_GAP);
    }
    if (cards_->songsTitle) {
        title(cards_->songsTitle);
        y = placeSongs(cards_->songs, y, width);
    }
    cards_->root->setSize(QSizeF(results_->content()->width(), y));
    results_->setContentHeight(y);
}

void SearchPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) place();
}

void SearchPage::place() {
    double top = chromeTop();
    // Without a shell (demos, tests) the bar lives in the page, below the chrome.
    if (bar_ && !env_.shell) {
        bar_->setPosition(QPointF(0, top));
        bar_->setSize(QSizeF(width(), bar_->implicitHeight()));
        top += bar_->implicitHeight();
    }
    top += TOP_GAP;
    message_->setPosition(QPointF(MESSAGE_X, top + MESSAGE_TOP));
    message_->setWidth(std::min(message_->implicitWidth(), std::max(0.0, width() - 2 * MESSAGE_X)));
    results_->setPosition(QPointF(0, 0));
    results_->setSize(size());
    results_->setPadding(top, BOTTOM_GAP + chromeBottom());
    layoutResults();
}

void SearchPage::markPlaying() {
    const services::PlayerState state = env_.player.state();
    const Song* current = state.current();
    for (SongTile* tile : cards_->songs) tile->setPlaying(current && current->id == tile->song().id);
}

}  // namespace apollo::ui
