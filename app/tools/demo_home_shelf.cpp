// SPDX-License-Identifier: AGPL-3.0-or-later
// Visual check for the Home shelf inside the real shell, on a made-up library of 400 albums whose covers are the
// files in ~/.cache/apollo/covers (read only). Nothing plays: the player only records. The album page here has no
// case of its own yet, so for the flight the demo hands the flight a target box itself.
// Usage: apollo-demo-home-shelf [--capture out.png] [--at MS] [--width W] [--height H] [--index N]
//                               [--scene rest|glide|drag|flight|back]
//   rest    the shelf facing album N (default 12)
//   glide   four cases on from N, caught mid-glide
//   drag    a mouse drag to the left, caught while held
//   flight  the facing case flying to the album page (try APOLLO_SLOWMO=8)
//   back    after landing, back to Home: the case flies home closing
#include <QDir>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <thread>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/server_cover_loader.hpp"
#include "apollo/ui/cd/case_flight.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/home_shelf.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/page_registry.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

const char* const WORDS[] = {"Midnight", "Glass",  "Orbit",  "Static", "Velvet", "Hollow", "Neon",  "Paper",
                             "Silver",   "Echoes", "Summer", "Atlas",  "Ghost",  "Signal", "Ember", "Tide"};

std::string words(int seed, int count) {
    std::string out;
    for (int i = 0; i < count; ++i) {
        if (i) out += ' ';
        out += WORDS[(seed * 7 + i * 5 + seed / 16) % 16];
    }
    return out;
}

/// A made-up library; cover ids are file paths. Answers after a short pause, like a server.
class DemoApi : public SubsonicApi {
public:
    DemoApi(QStringList covers, bool down) : covers_(std::move(covers)), down_(down) {}

    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int size, int offset) override {
        pause();
        std::vector<Album> page;
        for (int i = offset; i < std::min(COUNT, offset + size); ++i) page.push_back(album(i));
        return page;
    }
    AlbumWithSongs getAlbum(const std::string& id) override {
        pause();
        const int n = std::stoi(id.substr(2));
        const Album a = album(n);
        std::vector<Song> songs;
        const int discs = n == 3 ? 2 : 1;
        for (int disc = 1; disc <= discs; ++disc) {
            for (int t = 1; t <= 7; ++t) {
                const int k = n * 31 + disc * 11 + t;
                songs.push_back(Song{.id = id + "-" + std::to_string(disc) + "-" + std::to_string(t),
                                     .title = words(k, 1 + k % 3), .artist = a.artist, .artistId = a.artistId,
                                     .album = a.name, .albumId = a.id, .coverArt = a.coverArt,
                                     .durationSec = 140 + (k * 37) % 260, .track = t, .discNumber = disc,
                                     .suffix = "flac", .samplingRate = 44100, .bitDepth = 16, .starred = t == 4});
            }
        }
        return {a, songs};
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
    static constexpr int COUNT = 400;

    void pause() const {
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        if (down_) throw ApiError{"Connection refused"};
    }

    Album album(int i) const {
        std::optional<std::string> cover;
        if (!covers_.isEmpty() && i % 23 != 7) cover = covers_[i % covers_.size()].toStdString();
        const int artist = i / 3;
        return Album{.id = "al" + std::to_string(i), .name = words(i, 1 + i % 3),
                     .artist = "Artist " + std::to_string(artist), .artistId = "ar" + std::to_string(artist),
                     .coverArt = cover, .year = 1960 + (artist * 7) % 60 + i % 3, .songCount = 7,
                     .genre = i % 2 ? std::optional<std::string>("Rock") : std::nullopt};
    }

    QStringList covers_;
    bool down_;
};

class DemoPlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>& songs, int index) override {
        s.queue = songs;
        s.index = index;
        emit stateChanged();
    }
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t) override {}
    void jumpTo(int) override {}
    void setVolume(int) override {}
};

std::optional<std::string> readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), {});
}

HomeShelf* findShelf(QQuickItem* item) {
    if (auto* shelf = qobject_cast<HomeShelf*>(item); shelf && shelf->isVisible()) return shelf;
    for (QQuickItem* child : item->childItems()) {
        if (HomeShelf* found = findShelf(child)) return found;
    }
    return nullptr;
}

HomeShelf* findShelf(QQuickWindow& window) { return findShelf(window.contentItem()); }

void sendMouse(QQuickWindow& window, QEvent::Type type, QPointF at, Qt::MouseButtons buttons) {
    QMouseEvent event(type, at, at, Qt::LeftButton, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &event);
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    const QStringList args = app.arguments();
    auto value = [&](const char* flag, const QString& fallback = {}) {
        const qsizetype at = args.indexOf(QLatin1StringView(flag));
        return at >= 0 && at + 1 < args.size() ? args[at + 1] : fallback;
    };
    const QString capture = value("--capture");
    const QString scene = value("--scene", QStringLiteral("rest"));
    const int at = value("--at", QStringLiteral("2200")).toInt();
    const int index = value("--index", QStringLiteral("12")).toInt();

    QStringList covers;
    for (const QFileInfo& file :
         QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"*.jpg"}, QDir::Files, QDir::Name)) {
        covers << file.absoluteFilePath();
    }

    DemoApi api(covers, false);
    ServerCoverLoader loader(api, nullptr, {}, [](const std::string& url) { return readFile(url); });
    services::Executor work(2);
    LibraryData library(api, work);
    DemoPlayer player;
    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, false);

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(value("--width", QStringLiteral("1280")).toInt(), value("--height", QStringLiteral("820")).toInt());

    AppShell shell(glass, loader, player, ShellLayout::TopBar);
    shell.setParentItem(window.contentItem());
    auto size = [&] { shell.setSize(window.contentItem()->size()); };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);

    PageEnv env{.ui = shell.ui(),
                .player = player,
                .api = api,
                .library = library,
                .open =
                    [&shell](const Dest& dest) {
                        shell.open(dest);
                        // Stands in for the album page reporting its open case.
                        if (dest.kind == Dest::Kind::Album) {
                            QTimer::singleShot(120, &shell, [&shell, id = dest.id] {
                                const double w = std::min(560.0, shell.width() * 0.45);
                                shell.flight()->setTarget(id, QRectF(48, 150, w, w * 125 / 284));
                            });
                        }
                    },
                .back = [&shell] { shell.back(); },
                .notice = [&shell](const QString& text) { shell.showNotice(text); },
                .shell = &shell,
                .flight = shell.flight()};
    shell.setPageFactory(makePages(env));

    window.show();
    size();

    QTimer::singleShot(1200, &window, [&] {
        if (HomeShelf* shelf = findShelf(window)) shelf->jumpTo(index);
    });
    QTimer::singleShot(1500, &window, [&] {
        HomeShelf* shelf = findShelf(window);
        if (!shelf) return;
        if (scene == "glide") shelf->step(4);
        if (scene == "flight" || scene == "back") shelf->openCentre();
        if (scene == "drag") {
            const QPointF from = shelf->mapToScene(QPointF(shelf->width() / 2, shelf->stage()->y() + 60));
            sendMouse(window, QEvent::MouseButtonPress, from, Qt::LeftButton);
            for (int i = 1; i <= 12; ++i) {
                sendMouse(window, QEvent::MouseMove, from - QPointF(i * 20, 0), Qt::LeftButton);
            }
        }
    });
    bool wentBack = false;
    if (scene == "back") {
        QObject::connect(shell.flight(), &cd::CaseFlight::changed, &shell, [&] {
            if (!wentBack && !shell.flight()->active() && shell.flight()->landed()) {
                wentBack = true;
                QTimer::singleShot(300, &shell, [&] { shell.back(); });
            }
        });
    }
    if (!capture.isEmpty()) {
        QTimer::singleShot(at, &window, [&] {
            if (HomeShelf* shelf = findShelf(window)) std::printf("shelf %s\n", qPrintable(shelf->describe()));
            std::printf("flight %s active=%d opening=%d\n", qPrintable(shell.flight()->describe()),
                        shell.flight()->active(), shell.flight()->opening());
            std::fflush(stdout);
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
