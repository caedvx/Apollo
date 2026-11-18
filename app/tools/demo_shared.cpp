// SPDX-License-Identifier: AGPL-3.0-or-later
// Shared elements in the real shell with a made-up library (covers from ~/.cache/apollo/covers, read only) and a
// player that plays nothing: an artist's disc into their page, an album's case into its page, the player bar's case
// and disc into Now Playing, each there and back. Snaps the window at the given times to film the flights.
// Usage: apollo-demo-shared --scene artist|album|np|swap [--capture PREFIX] [--snaps MS,MS,...] [--reduce]
//   artist  opens the second artist on the wall at 600 ms, goes back at 2600 ms (times stretch with APOLLO_SLOWMO)
//   album   opens the first artist, then at 1800 ms their first album, back at 3800 ms
//   np      opens Now Playing at 600 ms, closes it at 2600 ms
//   swap    opens Now Playing, then at 1800 ms the next song (another album) comes on
// Each snap is saved as PREFIX-<ms>.png; the demo quits after the last one.
#include <QDir>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <algorithm>
#include <chrono>
#include <clocale>
#include <map>
#include <mutex>
#include <thread>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/artist_case_tile.hpp"
#include "apollo/ui/pages/artist_page.hpp"
#include "apollo/ui/pages/artists_page.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/page_registry.hpp"
#include "apollo/ui/shell/shared_elements.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

/// Holds one song and never plays a note: enough for the player bar and Now Playing.
class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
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
            const std::scoped_lock lock(albumsLock_);
            albums_[result.albums.back().id] = result.albums.back();
        }
        return result;
    }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string& id) override {
        const std::scoped_lock lock(albumsLock_);
        const auto known = albums_.find(id);
        return {known != albums_.end() ? known->second : Album{.id = id, .name = id}, {}};
    }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }

private:
    // Albums seen on artist pages, so an album page shows the case its tile showed. Asked from worker threads.
    std::mutex albumsLock_;
    std::map<std::string, Album> albums_;

    void refuse() const {
        if (fail) throw ApiError{"the server said no (demo)"};
    }
};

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

Song songFrom(const QStringList& covers, int n) {
    const std::string cover = covers.isEmpty() ? std::string() : covers[n % covers.size()].toStdString();
    return Song{.id = "s" + std::to_string(n), .title = n == 0 ? "Come Together" : "Something",
                .artist = "The Beatles", .album = n == 0 ? "Abbey Road" : "Let It Be", .albumId = "al" + std::to_string(n),
                .coverArt = cover, .durationSec = 259};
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

    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, args.contains(QStringLiteral("--reduce")));
    FileCovers covers;
    DemoApi api;
    for (const QFileInfo& file :
         QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"al-*.jpg"}, QDir::Files, QDir::Name)) {
        api.covers << file.absoluteFilePath();
    }
    FakePlayer player;
    player.s.queue = {songFrom(api.covers, 0), songFrom(api.covers, 7)};
    player.s.index = 0;
    player.s.playing = true;
    player.s.positionMs = 74'000;
    player.s.durationMs = 259'000;
    services::Executor work(2);
    LibraryData library(api, work, std::chrono::milliseconds{50});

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

    auto page = [&]() -> Page* {
        Page* found = nullptr;
        for (Page* item : shell.findChildren<Page*>()) {
            if (item->isEnabled() && item->isVisible()) found = item;
        }
        return found;
    };
    // Clicks the n-th card or case the page shows, the way a pointer would end up there.
    auto click = [&](int n) {
        Page* shown = page();
        auto* grid = shown ? shown->findChild<VirtualGrid*>() : nullptr;
        if (!grid) return;
        if (auto* tile = qobject_cast<Pressable*>(nthShown(grid, shown->chromeTop(), n))) emit tile->clicked();
    };
    auto at = [&](int ms, auto action) { QTimer::singleShot(motion::ms(ms), Qt::PreciseTimer, &window, action); };

    const QString scene = value("--scene");
    if (scene == "artist") {
        at(600, [&] { click(2); });
        at(2600, [&] { shell.back(); });
    } else if (scene == "album") {
        at(600, [&] { click(1); });
        at(1800, [&] { click(1); });
        at(3800, [&] { shell.back(); });
    } else if (scene == "np") {
        at(600, [&] { shell.setNowPlaying(true); });
        at(2600, [&] { shell.setNowPlaying(false); });
    } else if (scene == "swap") {
        at(600, [&] { shell.setNowPlaying(true); });
        at(1800, [&] {
            player.s.index = 1;
            emit player.stateChanged();
        });
    }

    const QString prefix = value("--capture");
    std::vector<int> snaps;
    for (const QString& t : value("--snaps").split(',', Qt::SkipEmptyParts)) snaps.push_back(t.toInt());
    if (!prefix.isEmpty() && !snaps.empty()) {
        const int last = *std::ranges::max_element(snaps);
        for (int t : snaps) {
            // Raw times: APOLLO_SLOWMO stretches the motion, the snaps say exactly when they are taken.
            QTimer::singleShot(t, Qt::PreciseTimer, &window, [&, t] {
                QStringList flying = shell.shared()->keys();
                std::fprintf(stderr, "snap %d flying [%s]\n", t, qPrintable(flying.join(',')));
                window.grabWindow().save(QStringLiteral("%1-%2.png").arg(prefix).arg(t));
                if (t == last) app.quit();
            });
        }
    }
    return app.exec();
}
