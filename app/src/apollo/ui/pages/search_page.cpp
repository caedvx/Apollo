// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/search_page.hpp"

#include <QFontMetricsF>
#include <QKeyEvent>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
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
constexpr double INSET = 12;  // section titles and rows sit this far in from the list's edge
constexpr double BOTTOM_GAP = 40;
constexpr double ARTIST_MIN = 168;
constexpr double ARTIST_GAP = 12;
constexpr double ALBUM_MIN = 168;
constexpr double ALBUM_GAP_X = 20;
constexpr double ALBUM_GAP_Y = 26;
constexpr double SONG_MIN = 300;  // CollectionPages TILE_MIN
constexpr double SONG_GAP = 10;
// The artist card (BrowsePages DiscCard, the disc drawn as a round cover).
constexpr double CARD_RADIUS = 22;
constexpr double CARD_PAD = 14;
constexpr double CARD_NAME_GAP = 12;

QString qs(const std::string& text) { return QString::fromStdString(text); }

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

/// An artist on a card: round cover, name, album count. Click opens the artist.
class ArtistCard : public ContextPressable {
public:
    ArtistCard(UiContext& ui, const Artist& artist, QQuickItem* parent) : ContextPressable(parent), artist_(artist) {
        auto* card = new RoundedRect(this);
        card->setColor(colors::Glass);
        card->setRadius(CARD_RADIUS);
        card_ = card;
        new HoverBackground(this, CARD_RADIUS);
        cover_ = new CoverImage(ui.covers, this);
        cover_->setCover(artist.coverArt ? qs(*artist.coverArt) : QString());
        name_ = new Text(qs(artist.name), type::body(), colors::OnBg, this);
        QString count;
        if (artist.albumCount) count = *artist.albumCount == 1 ? QStringLiteral("1 album") : QStringLiteral("%1 albums").arg(*artist.albumCount);
        count_ = new Text(count, type::detail(), colors::OnBgMuted, this);
        setObjectName(QStringLiteral("artist:") + qs(artist.id));
    }

    const Artist& artist() const { return artist_; }

    static double heightFor(double width) {
        return CARD_PAD + (width - 2 * CARD_PAD) + CARD_NAME_GAP + lineHeight(type::body()) + lineHeight(type::detail()) + CARD_PAD;
    }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        ContextPressable::geometryChange(next, previous);
        card_->setSize(next.size());
        const double side = std::max(0.0, next.width() - 2 * CARD_PAD);
        cover_->setPosition(QPointF(CARD_PAD, CARD_PAD));
        cover_->setSize(QSizeF(side, side));
        cover_->setRadius(side / 2);
        double y = CARD_PAD + side + CARD_NAME_GAP;
        for (Text* text : {name_, count_}) {
            const double w = std::min(side, text->implicitWidth());
            text->setWidth(w);
            text->setPosition(QPointF((next.width() - w) / 2, y));
            y += text->implicitHeight();
        }
    }

private:
    Artist artist_;
    RoundedRect* card_;
    CoverImage* cover_;
    Text* name_;
    Text* count_;
};

/// Tiles of at least `minWidth` filling `width` (as many columns as fit), laid out row by row from `top`.
/// Returns the y just below the last row.
template <class Tile>
double placeTiles(const std::vector<Tile*>& tiles, double top, double width, double minWidth, double gapX, double gapY,
                  const std::function<double(double)>& heightFor) {
    if (tiles.empty()) return top;
    const virtual_layout::Grid g = virtual_layout::grid(width, minWidth, gapX, gapY, heightFor);
    for (size_t i = 0; i < tiles.size(); ++i) {
        const int column = static_cast<int>(i) % g.columns;
        const int row = static_cast<int>(i) / g.columns;
        tiles[i]->setPosition(QPointF(INSET + column * (g.tileWidth + gapX), top + row * g.stride));
        tiles[i]->setSize(QSizeF(g.tileWidth, g.tileHeight));
    }
    const int rows = (static_cast<int>(tiles.size()) + g.columns - 1) / g.columns;
    return top + rows * g.stride - gapY;
}

}  // namespace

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
    std::vector<ArtistCard*> artists;
    std::vector<AlbumTile*> albums;
    std::vector<SongRow*> songs;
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
    QTimer::singleShot(50, this, [this] {
        if (bar_) bar_->field->focusField();
    });
    show();
    place();
}

SearchPage::~SearchPage() = default;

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
        for (const Artist& artist : r.artists) {
            auto* card = new ArtistCard(env_.ui, artist, root);
            connect(card, &Pressable::clicked, this, [this, id = artist.id] { env_.open(Dest{Dest::Kind::Artist, qs(id)}); });
            connect(card, &ContextPressable::contextRequested, this, [this, card](QPointF at) {
                ContextMenu::open(env_.ui, card, at, menus::forArtist(env_, card->artist()));
            });
            cards_->artists.push_back(card);
        }
    }
    if (!r.albums.empty()) {
        cards_->albumsTitle = new SectionTitle(QStringLiteral("Albums"), QString::number(r.albums.size()), root);
        for (const Album& album : r.albums) {
            auto* tile = new AlbumTile(env_.ui, root);
            tile->setAlbum(album);
            tile->setObjectName(QStringLiteral("album:") + qs(album.id));
            connect(tile, &Pressable::clicked, this, [this, id = album.id] { env_.open(Dest{Dest::Kind::Album, qs(id)}); });
            connect(tile, &AlbumTile::playClicked, this, [this, id = album.id] { playAlbum(env_, id); });
            connect(tile, &ContextPressable::contextRequested, this, [this, tile](QPointF at) {
                ContextMenu::open(env_.ui, tile, at, menus::forAlbum(env_, tile->album()));
            });
            cards_->albums.push_back(tile);
        }
    }
    if (!r.songs.empty()) {
        cards_->songsTitle = new SectionTitle(QStringLiteral("Songs"), QString::number(r.songs.size()), root);
        for (size_t i = 0; i < r.songs.size(); ++i) {
            const Song& song = r.songs[i];
            auto* row = new SongRow(env_.ui, root);
            row->setShowAlbum(true);
            row->setSong(song, static_cast<int>(i) + 1);
            row->setStarred(env_.library.isStarred(song.id, song.starred));
            row->setObjectName(QStringLiteral("song:") + qs(song.id));
            // The found songs become the queue, starting at this one (BrowsePages playQueue(r.songs, i)).
            connect(row, &Pressable::clicked, this, [this, i] {
                if (result_ && i < result_->songs.size()) env_.player.playQueue(result_->songs, static_cast<int>(i));
            });
            connect(row, &ContextPressable::contextRequested, this, [this, row](QPointF at) {
                ContextMenu::open(env_.ui, row, at, menus::forSong(env_, row->song()));
            });
            connect(row, &SongRow::starToggled, this, [this, id = song.id](bool starred) {
                env_.library.setStarred(StarTargets{.songIds = {id}}, starred);
            });
            cards_->songs.push_back(row);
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
    if (cards_->artistsTitle) {
        title(cards_->artistsTitle);
        y = placeTiles(cards_->artists, y, width, ARTIST_MIN, ARTIST_GAP, ARTIST_GAP, &ArtistCard::heightFor);
    }
    if (cards_->albumsTitle) {
        title(cards_->albumsTitle);
        y = placeTiles(cards_->albums, y, width, ALBUM_MIN, ALBUM_GAP_X, ALBUM_GAP_Y, &AlbumTile::heightFor);
    }
    if (cards_->songsTitle) {
        title(cards_->songsTitle);
        y = placeTiles(cards_->songs, y, width, SONG_MIN, SONG_GAP, SONG_GAP,
                       [](double) { return SongRow::heightFor(true); });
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
    for (SongRow* row : cards_->songs) row->setPlaying(current && current->id == row->song().id);
}

}  // namespace apollo::ui
