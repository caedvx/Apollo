// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/artists_page.hpp"

#include <QFontMetricsF>
#include <algorithm>
#include <cmath>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/shared_elements.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// BrowsePages DiscCard: 22 px glass card, 14 px inside, 12 px between the disc and the name.
constexpr double CARD_RADIUS = 22;
constexpr double CARD_PAD = 14;
constexpr double CARD_TEXT_GAP = 12;

// BrowsePages ArtistsScreen: GridCells.Adaptive(176 dp), 12 dp apart, 16 dp at the sides, 4 dp below the
// header, 40 dp above the player bar.
constexpr double MIN_CARD = 176;
constexpr double CARD_GAP = 12;
constexpr double SIDE = 16;
constexpr double TOP_GAP = 4;
constexpr double BOTTOM_GAP = 40;

// The glass header: 14 px around, title 30 px, letters 12 px with 6 x 3 px around each, 2 px apart, 10 px below the
// title row.
constexpr double HEADER_PAD = 14;
constexpr double TITLE_SIZE = 30;
constexpr double LETTER_SIZE = 12;
constexpr double LETTER_PAD_X = 6;
constexpr double LETTER_PAD_Y = 3;
constexpr double LETTER_GAP = 2;
constexpr double LETTER_RADIUS = 6;
constexpr double LETTERS_TOP = 10;

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

QFont sized(QFont font, double px) {
    font.setPointSizeF(px * 0.75);  // px to pt, as theme.cpp
    return font;
}

QFont titleFont() {
    QFont font = sized(type::display(), TITLE_SIZE);
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * TITLE_SIZE);
    return font;
}

/// "#" then A to Z, the order of the jump row.
QString rack() { return QStringLiteral("#ABCDEFGHIJKLMNOPQRSTUVWXYZ"); }

}  // namespace

QChar artistLetter(const QString& name) {
    QStringView rest(name);
    if (rest.startsWith(u"The ") || rest.startsWith(u"the ")) rest = rest.mid(4);
    if (rest.isEmpty()) return u'#';
    const QChar first = rest.front().toUpper();
    return first >= u'A' && first <= u'Z' ? first : QChar(u'#');
}

std::map<QChar, int> artistLetterStarts(const std::vector<Artist>& artists) {
    std::map<QChar, int> starts;
    for (size_t i = 0; i < artists.size(); ++i) {
        // emplace keeps the first index a letter was seen at.
        starts.emplace(artistLetter(QString::fromStdString(artists[i].name)), static_cast<int>(i));
    }
    return starts;
}

QString artistAlbumCount(int count) {
    return count == 1 ? QStringLiteral("1 album") : QStringLiteral("%1 albums").arg(count);
}

// --- ArtistCard ---

ArtistCard::ArtistCard(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
    glass_ = new Glass(ui.ambient, ui.glass, GlassKind::Card, CARD_RADIUS, this);
    hover_ = new HoverBackground(this, CARD_RADIUS);
    disc_ = new cd::Disc(ui, this);
    disc_->setSpins(false);  // a wall holds dozens; none of them plays
    name_ = new Text(QString(), type::body(), colors::OnBg, this);
    albums_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
}

void ArtistCard::setArtist(const Artist& artist) {
    artist_ = artist;
    const QString name = QString::fromStdString(artist.name);
    disc_->setCover(artist.coverArt ? QString::fromStdString(*artist.coverArt) : QString());
    disc_->setPrint(name);
    // Wherever the card is shown (Artists, Favourites, Search), its disc flies into the artist's page.
    shared::tag(disc_, QStringLiteral("disc-%1").arg(QString::fromStdString(artist.id)));
    name_->setText(name);
    albums_->setText(artist.albumCount ? artistAlbumCount(*artist.albumCount) : QString());
    layout();
}

double ArtistCard::heightFor(double width) {
    const double side = std::max(0.0, width - CARD_PAD * 2);
    return CARD_PAD + side + CARD_TEXT_GAP + lineHeight(type::body()) + lineHeight(type::detail()) + CARD_PAD;
}

void ArtistCard::geometryChange(const QRectF& next, const QRectF& previous) {
    ContextPressable::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void ArtistCard::layout() {
    glass_->setSize(size());
    const double side = std::max(0.0, width() - CARD_PAD * 2);
    disc_->setPosition(QPointF(CARD_PAD, CARD_PAD));
    disc_->setSize(QSizeF(side, side));

    // Centred under the disc; a name wider than the card is cut short with "…".
    auto centre = [&](Text* text, double y) {
        const double w = std::min(text->implicitWidth(), side);
        text->setWidth(w);
        text->setPosition(QPointF(std::round(CARD_PAD + (side - w) / 2), y));
    };
    const double textTop = CARD_PAD + side + CARD_TEXT_GAP;
    centre(name_, textTop);
    centre(albums_, textTop + lineHeight(type::body()));
}

// --- ArtistsHeader ---

ArtistsHeader::ArtistsHeader(QQuickItem* parent) : QQuickItem(parent) {
    title_ = new Text(QStringLiteral("Artists"), titleFont(), colors::OnBg, this);
    count_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    const QFont letterFont = sized(type::label(), LETTER_SIZE);
    for (QChar letter : rack()) {
        auto* button = new Pressable(this);
        new HoverBackground(button, LETTER_RADIUS);
        auto* label = new Text(QString(letter), letterFont, colors::Faint, button);
        label->setPosition(QPointF(LETTER_PAD_X, LETTER_PAD_Y));
        button->setSize(QSizeF(label->implicitWidth() + LETTER_PAD_X * 2, label->implicitHeight() + LETTER_PAD_Y * 2));
        button->setEnabled(false);
        QObject::connect(button, &Pressable::clicked, button, [this, letter] {
            if (onLetter) onLetter(letter);
        });
        letters_.emplace_back(letter, button);
    }
    layout();
}

void ArtistsHeader::setCount(int artists) {
    count_->setText(artists > 0 ? QStringLiteral("%1 artists").arg(artists) : QString());
    layout();
}

void ArtistsHeader::setLetters(const std::map<QChar, int>& starts) {
    for (auto& [letter, button] : letters_) {
        const bool used = starts.contains(letter);
        button->setEnabled(used);
        // The label is the button's only Text child.
        for (QQuickItem* child : button->childItems()) {
            if (auto* text = dynamic_cast<Text*>(child)) text->setColor(used ? colors::OnBg : colors::Faint);
        }
    }
}

Pressable* ArtistsHeader::letterButton(QChar letter) const {
    for (const auto& [l, button] : letters_) {
        if (l == letter) return button;
    }
    return nullptr;
}

void ArtistsHeader::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width()) layout();
}

void ArtistsHeader::layout() {
    const double titleH = title_->implicitHeight();
    title_->setPosition(QPointF(HEADER_PAD, HEADER_PAD));
    // The count sits at the right end of the title row, centred on it.
    count_->setPosition(QPointF(width() - HEADER_PAD - count_->implicitWidth(),
                                HEADER_PAD + (titleH - count_->implicitHeight()) / 2));
    count_->setVisible(!count_->text().isEmpty() && width() > 0);
    title_->setWidth(std::max(0.0, width() - HEADER_PAD * 3 - count_->implicitWidth()));

    double x = HEADER_PAD;
    const double y = HEADER_PAD + titleH + LETTERS_TOP;
    double rowH = 0;
    for (auto& [letter, button] : letters_) {
        button->setPosition(QPointF(x, y));
        x += button->width() + LETTER_GAP;
        rowH = std::max(rowH, button->height());
    }
    setImplicitHeight(y + rowH + HEADER_PAD);
}

// --- ArtistsPage ---

ArtistsPage::ArtistsPage(PageEnv& env, QQuickItem* parent) : Page(parent), env_(env) {
    grid_ = new VirtualGrid(this);
    grid_->setMinTileWidth(MIN_CARD);
    grid_->setGaps(CARD_GAP, CARD_GAP);
    grid_->setGutter(SIDE);
    grid_->setTileHeight(&ArtistCard::heightFor);
    grid_->setDelegate(
        [this](QQuickItem* parent) {
            auto* card = new ArtistCard(env_.ui, parent);
            // The card is rebound as the grid scrolls, so read its artist when clicked, not now.
            connect(card, &Pressable::clicked, this, [this, card] {
                env_.open(Dest{Dest::Kind::Artist, QString::fromStdString(card->artist().id)});
            });
            connect(card, &ContextPressable::contextRequested, this, [this, card](QPointF at) { openMenu(card, at); });
            return card;
        },
        [this](QQuickItem* item, int index) {
            static_cast<ArtistCard*>(item)->setArtist(artists_[static_cast<size_t>(index)]);
        });

    header_ = new ArtistsHeader;
    header_->onLetter = [this](QChar letter) { jumpTo(letter); };
    if (env_.shell) {
        env_.shell->claimHeader(this, header_);
    } else {
        grid_->setHeader(header_);
    }

    message_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    message_->setVisible(false);

    // The first load fades in (Pages Loaded.show).
    grid_->setOpacity(0);
    reveal_ = new Tween(0, [this](double v) { grid_->setOpacity(v); }, this);

    connect(this, &Page::chromeChanged, this, &ArtistsPage::place);
    connect(&env_.library, &LibraryData::changed, this, &ArtistsPage::load);
    place();
    load();
}

void ArtistsPage::load() {
    env_.library.artists(
        this, [this](const std::vector<Artist>& artists) { show(artists); },
        [this](const QString& message) { fail(message); });
}

void ArtistsPage::show(const std::vector<Artist>& artists) {
    const bool first = loading_;
    loading_ = false;
    error_.clear();
    message_->setVisible(false);
    artists_ = artists;
    starts_ = artistLetterStarts(artists_);
    if (header_) {
        header_->setCount(static_cast<int>(artists_.size()));
        header_->setLetters(starts_);
    }
    grid_->setCount(static_cast<int>(artists_.size()));
    if (first) reveal_->to(1, motion::MOVE);
    else reveal_->jump(1);
}

void ArtistsPage::fail(const QString& message) {
    loading_ = false;
    error_ = message;
    // Keep what is already shown when only a reload failed.
    if (!artists_.empty()) return;
    message_->setText(QStringLiteral("Couldn't load this: ") + message);
    message_->setVisible(true);
    place();
}

bool ArtistsPage::jumpTo(QChar letter) {
    auto it = starts_.find(letter);
    if (it == starts_.end()) return false;
    const virtual_layout::Grid g = grid_->metrics();
    const int row = it->second / std::max(1, g.columns);
    grid_->scrollTo(grid_->headerHeight() + row * g.stride, true);
    return true;
}

bool ArtistsPage::pageKey(int key) { return grid_->scrollKey(key); }

void ArtistsPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) place();
}

void ArtistsPage::place() {
    grid_->setSize(size());
    grid_->setPadding(chromeTop() + TOP_GAP, BOTTOM_GAP + chromeBottom());
    // Centred in the room between the chrome, as Pages shows a failure.
    message_->setWidth(std::min(message_->implicitWidth(), std::max(0.0, width() - metrics::GUTTER * 2)));
    const double room = height() - chromeTop() - chromeBottom();
    message_->setPosition(QPointF(std::round((width() - message_->width()) / 2),
                                  std::round(chromeTop() + (room - message_->implicitHeight()) / 2)));
}

void ArtistsPage::openMenu(ArtistCard* card, QPointF scenePos) {
    ContextMenu::open(env_.ui, card, scenePos, menus::forArtist(env_, card->artist()));
}

}  // namespace apollo::ui
