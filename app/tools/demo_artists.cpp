// SPDX-License-Identifier: AGPL-3.0-or-later
// The Artists and Artist pages inside the real shell, with a made-up library (covers from ~/.cache/apollo/covers,
// read only) and a player that plays nothing, for GPU captures.
// Usage: apollo-demo-artists [--capture FILE] [--artist N] [--letter L] [--menu] [--hover] [--scroll PX] [--fail]
//   --artist N  opens the N-th artist of the list
//   --letter L  clicks letter L in the header's A–Z row
//   --menu      right-clicks the second card (or album case) before capturing
//   --hover     rests the pointer on the right side of the first card (or album case)
//   --scroll PX scrolls the grid down by PX
//   --fail      the server refuses every request, to show the error state
#include <QDir>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QMetaObject>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <chrono>
#include <clocale>
#include <thread>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/artist_page.hpp"
#include "apollo/ui/pages/artists_page.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/page_registry.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

class SilentPlayer : public services::PlayerActions {
public:
    services::PlayerState state() const override { return {}; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t) override {}
    void jumpTo(int) override {}
    void setVolume(int) override {}
};

/// Covers are files: the id is a path. Read and decoded on a worker.
class FileCovers : public CoverLoader {
public:
    QImage get(const QString& coverArt, int) override {
        if (auto it = images_.constFind(coverArt); it != images_.constEnd()) return *it;
        if (pending_.contains(coverArt)) return {};
        pending_.insert(coverArt);
        work_.post([this, coverArt] {
            QImage image(coverArt);
            QMetaObject::invokeMethod(this, [this, coverArt, image] {
                images_.insert(coverArt, image);
                emit loaded(coverArt);
            }, Qt::QueuedConnection);
        });
        return {};
    }

private:
    QHash<QString, QImage> images_;
    QSet<QString> pending_;
    services::Executor work_;
};

const char* const NAMES[] = {"The Midnight Orbit", "Atlas Ember",   "Velvet Static", "Hollow Tide",   "Neon Paper",
                             "Silver Echoes",      "Summer Ghost",  "Signal Glass",  "Kanye West",    "Ye",
                             "2 Lanes",            "Ébène",         "The Lanterns",  "Quiet Harbour", "Ruby Fields",
                             "Orchid Hours",       "Dusk Machines", "Ivory Coastline", "June Parade", "Morrow",
                             "Pale Comet",         "Wren & Bell",   "Year Zero",     "Xylo",          "Fable Street",
                             "Glass Animals Club", "Copper Moon",   "Brightline",    "Low Weather",   "Tin Sparrow"};
const char* const WORDS[] = {"Midnight", "Glass", "Orbit", "Static", "Velvet", "Hollow", "Neon", "Paper",
                             "Silver", "Echoes", "Summer", "Atlas", "Ghost", "Signal", "Ember", "Tide"};

/// A made-up library: every artist id is "ar<n>", n into NAMES; Ye ("ar9") is an alias of Kanye West ("ar8").
class DemoApi : public SubsonicApi {
public:
    QStringList covers;
    bool fail = false;

    std::string cover(int i) const {
        if (covers.isEmpty() || i % 11 == 5) return {};  // a few without art
        return covers[i % covers.size()].toStdString();
    }
    void ping() override {}
    std::vector<Artist> getArtists() override {
        refuse();
        std::vector<Artist> out;
        for (int i = 0; i < int(std::size(NAMES)); ++i) {
            std::optional<std::string> art = cover(i * 3);
            if (art && art->empty()) art.reset();
            out.push_back({.id = "ar" + std::to_string(i), .name = NAMES[i], .coverArt = art, .albumCount = 1 + i % 7});
        }
        return out;
    }
    ArtistWithAlbums getArtist(const std::string& id) override {
        refuse();
        std::this_thread::sleep_for(std::chrono::milliseconds{150});  // a server's pause, to see the fade
        const int n = std::stoi(id.substr(2));
        ArtistWithAlbums result{{.id = id, .name = NAMES[n], .coverArt = cover(n * 3)}, {}};
        for (int k = 0; k < 1 + n % 7; ++k) {
            const int seed = n * 7 + k;
            std::optional<std::string> art = cover(seed + 1);
            if (art && art->empty()) art.reset();
            result.albums.push_back({.id = id + "-al" + std::to_string(k),
                                     .name = std::string(WORDS[seed % 16]) + " " + WORDS[(seed * 5 + 3) % 16],
                                     .artist = NAMES[n], .artistId = id, .coverArt = art, .year = 1994 + (seed * 3) % 30});
        }
        return result;
    }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string& id) override { return {{.id = id, .name = id}, {}}; }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }

private:
    void refuse() const {
        if (fail) throw ApiError{"the server said no (demo)"};
    }
};

void rightClick(QQuickWindow& window, QQuickItem* item) {
    const QPointF at = item->mapToScene(QPointF(item->width() * 0.5, item->width() * 0.4));
    QMouseEvent press(QEvent::MouseButtonPress, at, at, at, Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, at, at, at, Qt::RightButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &release);
}

void hover(QQuickWindow& window, QQuickItem* item) {
    const QPointF at = item->mapToScene(QPointF(item->width() * 0.85, item->width() * 0.4));
    QMouseEvent move(QEvent::MouseMove, at, at, at, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &move);
}

/// The n-th grid item (from 1) that sits wholly below the header.
QQuickItem* nthShown(VirtualGrid* view, double top, int n) {
    view->relayout();
    int seen = 0;
    for (int i = view->shown().first; i < view->shown().last; ++i) {
        QQuickItem* tile = view->itemAt(i);
        if (!tile || tile->mapToScene(QPointF(0, 0)).y() < top) continue;
        if (++seen == n) return tile;
    }
    return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    const QStringList args = app.arguments();
    auto value = [&](const char* flag) {
        qsizetype at = args.indexOf(QLatin1StringView(flag));
        return at >= 0 && at + 1 < args.size() ? args[at + 1] : QString();
    };
    auto has = [&](const char* flag) { return args.contains(QLatin1StringView(flag)); };

    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, false);
    SilentPlayer player;
    FileCovers covers;

    DemoApi api;
    api.fail = has("--fail");
    for (const QFileInfo& file :
         QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"al-*.jpg"}, QDir::Files, QDir::Name)) {
        api.covers << file.absoluteFilePath();
    }
    services::Executor work(2);
    LibraryData library(api, work, std::chrono::milliseconds{50});
    library.setAliases(ArtistAliases({{"ar9", "ar8"}}, {{"ar8", {"ar8", "ar9"}}}, {{"ar8", "Kanye West"}}));

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);

    AppShell shell(glass, covers, player, ShellLayout::TopBar);
    shell.setParentItem(window.contentItem());
    auto size = [&] { shell.setSize(window.contentItem()->size()); };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);

    PageEnv env{.ui = shell.ui(),
                .player = player,
                .api = api,
                .library = library,
                .open = [&shell](Dest dest) { shell.open(dest); },
                .back = [&shell] { shell.back(); },
                .notice = [&shell](QString text) { shell.showNotice(text); },
                .shell = &shell};
    shell.setPageFactory(makePages(env));
    shell.root(Dest{Dest::Kind::Artists, {}});

    window.show();
    size();

    // Each step waits for the one before to settle (loads and fades).
    auto page = [&]() -> Page* {
        Page* found = nullptr;
        for (Page* item : shell.findChildren<Page*>()) {
            if (item->isEnabled() && item->isVisible()) found = item;
        }
        return found;
    };
    const QString artist = value("--artist");
    if (!artist.isEmpty()) {
        QTimer::singleShot(500, &window, [&, artist] {
            if (auto* artists = qobject_cast<ArtistsPage*>(page())) {
                const auto& list = artists->artists();
                const size_t n = std::min(list.size() - 1, size_t(artist.toInt()));
                if (!list.empty()) shell.open(Dest{Dest::Kind::Artist, QString::fromStdString(list[n].id)});
            }
        });
    }
    const QString letter = value("--letter");
    if (!letter.isEmpty()) {
        QTimer::singleShot(600, &window, [&, letter] {
            if (auto* artists = qobject_cast<ArtistsPage*>(page())) {
                if (Pressable* button = artists->header()->letterButton(letter.at(0).toUpper())) emit button->clicked();
            }
        });
    }
    const double scroll = value("--scroll").toDouble();
    if (scroll > 0) {
        QTimer::singleShot(1100, &window, [&, scroll] {
            if (auto* view = page()->findChild<VirtualGrid*>()) view->scrollTo(scroll);
        });
    }
    if (has("--menu")) {
        QTimer::singleShot(1500, &window, [&] {
            if (auto* view = page()->findChild<VirtualGrid*>()) {
                if (QQuickItem* tile = nthShown(view, page()->chromeTop(), 2)) rightClick(window, tile);
            }
        });
    }
    if (has("--hover")) {
        QTimer::singleShot(1400, &window, [&] {
            if (auto* view = page()->findChild<VirtualGrid*>()) {
                if (QQuickItem* tile = nthShown(view, page()->chromeTop(), 1)) hover(window, tile);
            }
        });
    }
    if (const QString capture = value("--capture"); !capture.isEmpty()) {
        QTimer::singleShot(2200, &window, [&, capture] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
