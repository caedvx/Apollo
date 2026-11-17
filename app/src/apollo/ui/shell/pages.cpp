// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/pages.hpp"

#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

void Page::setChrome(double top, double bottom) {
    if (top == chromeTop_ && bottom == chromeBottom_) return;
    chromeTop_ = top;
    chromeBottom_ = bottom;
    emit chromeChanged();
}

bool Page::pageKey(int) { return false; }

QString destTitle(Dest::Kind kind) {
    using K = Dest::Kind;
    switch (kind) {
        case K::Home: return QStringLiteral("Home");
        case K::Songs: return QStringLiteral("Songs");
        case K::Playlists: return QStringLiteral("Playlists");
        case K::Favourites: return QStringLiteral("Favourites");
        case K::Playlist: return QStringLiteral("Playlist");
        case K::Search: return QStringLiteral("Search");
        case K::Artists: return QStringLiteral("Artists");
        case K::Settings: return QStringLiteral("Settings");
        case K::Equalizer: return QStringLiteral("Equalizer");
        case K::Album: return QStringLiteral("Album");
        case K::Artist: return QStringLiteral("Artist");
    }
    return {};
}

bool startsBelowChrome(Dest::Kind kind) {
    return kind == Dest::Kind::Home || kind == Dest::Kind::Settings || kind == Dest::Kind::Equalizer;
}

PlaceholderPage::PlaceholderPage(const QString& title, QQuickItem* parent)
    : Page(parent), title_(new Text(title, type::display(), colors::OnBg, this)) {
    connect(this, &Page::chromeChanged, this, &PlaceholderPage::place);
    place();
}

void PlaceholderPage::setTitle(const QString& title) { title_->setText(title); }

void PlaceholderPage::place() { title_->setPosition(QPointF(metrics::GUTTER, chromeTop() + metrics::GUTTER)); }

PageFactory placeholderPages() {
    return [](const Dest& dest, QQuickItem* parent) -> Page* {
        QString title = destTitle(dest.kind);
        if (!dest.id.isEmpty()) title += QStringLiteral(" · ") + dest.id;
        return new PlaceholderPage(title, parent);
    };
}

}  // namespace apollo::ui
