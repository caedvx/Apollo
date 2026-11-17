// SPDX-License-Identifier: AGPL-3.0-or-later
// Visual and speed check for the library building blocks: a VirtualGrid of 2000 albums (real covers from
// ~/.cache/apollo/covers, read only) beside a VirtualList of 20000 songs, both scrolled before the capture.
// Usage: apollo-demo-library [--capture out.png] [--top] [--menu] [--bench]
//   --top    stays at the top (headers) instead of scrolling to the middle
//   --menu   opens a context menu on an album before capturing
//   --bench  scrolls the song list frame by frame for a few seconds, prints frame times, then quits
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <algorithm>
#include <clocale>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/ui/art/server_cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

/// Cover ids are file paths; nothing else is used.
class FileApi : public SubsonicApi {
public:
    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string&) override { throw ApiError{"unused"}; }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
};

std::optional<std::string> readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), {});
}

const char* const WORDS[] = {"Midnight", "Glass",  "Orbit",  "Static", "Velvet", "Hollow", "Neon",  "Paper",
                             "Silver",   "Echoes", "Summer", "Atlas",  "Ghost",  "Signal", "Ember", "Tide"};

QString words(int seed, int count) {
    QStringList out;
    for (int i = 0; i < count; ++i) out << WORDS[(seed * 7 + i * 5 + seed / 16) % 16];
    return out.join(' ');
}

struct Timings {
    std::mutex mutex;
    std::vector<qint64> swaps;     // ns since start, one per frame shown
    std::vector<qint64> guiWork;   // ns the UI thread spent from animating to synchronised, per frame
    qint64 animatedAt = 0;
};

void report(const char* name, std::vector<qint64> swaps, std::vector<qint64> work) {
    std::vector<double> intervals;
    for (size_t i = 1; i < swaps.size(); ++i) intervals.push_back((swaps[i] - swaps[i - 1]) / 1e6);
    if (intervals.empty()) return;
    std::vector<double> sorted = intervals;
    std::sort(sorted.begin(), sorted.end());
    double sum = 0;
    for (double v : intervals) sum += v;
    const auto over = std::count_if(intervals.begin(), intervals.end(), [](double v) { return v > 20; });
    std::vector<double> gui;
    for (qint64 w : work) gui.push_back(w / 1e6);
    std::sort(gui.begin(), gui.end());
    double guiSum = 0;
    for (double v : gui) guiSum += v;
    std::printf("%s: %zu frames, interval mean %.2f ms, p50 %.2f, p99 %.2f, max %.2f, over 20 ms: %td; "
                "UI thread per frame mean %.2f ms, p99 %.2f, max %.2f\n",
                name, intervals.size(), sum / intervals.size(), sorted[sorted.size() / 2],
                sorted[std::min(sorted.size() - 1, sorted.size() * 99 / 100)], sorted.back(), over,
                gui.empty() ? 0 : guiSum / gui.size(), gui.empty() ? 0 : gui[std::min(gui.size() - 1, gui.size() * 99 / 100)],
                gui.empty() ? 0 : gui.back());
    std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    QString capture;
    const QStringList args = app.arguments();
    for (qsizetype i = 1; i + 1 < args.size(); ++i) {
        if (args[i] == "--capture") capture = args[i + 1];
    }
    const bool menu = args.contains("--menu");
    const bool bench = args.contains("--bench");
    const bool top = args.contains("--top");

    QStringList covers;
    for (const QFileInfo& file : QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"*.jpg"}, QDir::Files, QDir::Name)) {
        covers << file.absoluteFilePath();
    }
    auto coverFor = [&](int i) -> std::optional<std::string> {
        if (covers.isEmpty() || i % 23 == 7) return std::nullopt;  // a few albums without art
        return covers[i % covers.size()].toStdString();
    };

    std::vector<Album> albums;
    for (int i = 0; i < 2000; ++i) {
        albums.push_back(Album{.id = "al" + std::to_string(i), .name = words(i, 1 + i % 3).toStdString(),
                               .artist = ("Artist " + std::to_string(i / 4)), .coverArt = coverFor(i),
                               .year = 1968 + i % 57});
    }
    std::vector<Song> songs;
    for (int i = 0; i < 20000; ++i) {
        const Album& album = albums[static_cast<size_t>(i / 10)];
        songs.push_back(Song{.id = "s" + std::to_string(i), .title = words(i * 3 + 1, 1 + i % 4).toStdString(),
                             .artist = album.artist, .album = album.name, .albumId = album.id,
                             .coverArt = album.coverArt, .durationSec = 95 + (i * 37) % 300, .track = i % 10 + 1,
                             .starred = i % 17 == 0});
    }

    FileApi api;
    ServerCoverLoader loader(api, nullptr, {}, [](const std::string& url) { return readFile(url); });
    GlassPrefs prefs;
    prefs.set(GlassStyle::Balanced, false);

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);
    QQuickItem* root = window.contentItem();

    auto* scene = new QQuickItem(root);
    auto* ground = new RoundedRect(scene);
    ground->setColor(colors::Surface1);
    Backdrop backdrop(scene, root);
    UiContext ui{prefs, loader, backdrop, backdrop};

    auto* grid = new VirtualGrid(scene);
    grid->setGutter(metrics::GUTTER);
    grid->setPadding(20, 40);
    grid->setTileHeight(&AlbumTile::heightFor);
    auto* header = new PageHeader(ui, "Albums", "2000 albums · grid of AlbumTile");
    header->addAction("Play", "play_arrow", true);
    header->addAction("Shuffle", "shuffle");
    grid->setHeader(header);
    grid->setDelegate([&](QQuickItem* parent) { return new AlbumTile(ui, parent); },
                      [&](QQuickItem* item, int i) { static_cast<AlbumTile*>(item)->setAlbum(albums[static_cast<size_t>(i)]); });
    grid->setCount(static_cast<int>(albums.size()));

    auto* list = new VirtualList(scene);
    list->setGutter(16);
    list->setPadding(20, 40);
    list->setRowHeight(SongRow::heightFor(true));
    list->setHeader(new SectionTitle("Songs", "20000 · VirtualList of SongRow"));
    list->setDelegate(
        [&](QQuickItem* parent) {
            auto* row = new SongRow(ui, parent);
            row->setShowAlbum(true);
            return row;
        },
        [&](QQuickItem* item, int i) {
            auto* row = static_cast<SongRow*>(item);
            row->setSong(songs[static_cast<size_t>(i)], i + 1);
            row->setPlaying(i == 6012);
        });
    list->setCount(static_cast<int>(songs.size()));

    auto layout = [&] {
        const QSizeF size(window.width(), window.height());
        scene->setSize(size);
        ground->setSize(size);
        const double split = std::round(size.width() * 0.58);
        grid->setPosition(QPointF(0, 0));
        grid->setSize(QSizeF(split, size.height()));
        list->setPosition(QPointF(split, 0));
        list->setSize(QSizeF(size.width() - split, size.height()));
    };
    QObject::connect(&window, &QWindow::widthChanged, &window, layout);
    QObject::connect(&window, &QWindow::heightChanged, &window, layout);
    layout();

    window.show();

    // Scroll somewhere in the middle of both, as the capture's subject.
    QTimer::singleShot(300, &window, [&] {
        if (top) return;
        grid->scrollTo(5200);
        list->relayout();
        list->scrollTo(6000 * list->rowHeight());
    });
    if (menu) {
        QTimer::singleShot(900, &window, [&] {
            grid->relayout();
            QQuickItem* tile = grid->itemAt(grid->shown().first + 5);
            if (!tile) tile = grid;
            const QPointF at = tile->mapToScene(QPointF(tile->width() * 0.6, tile->width() * 0.4));
            ContextMenu::open(ui, grid, at,
                              {{"shuffle", "Instant mix", {}},
                               {"playlist_play", "Play next", {}},
                               {"add_to_queue", "Add to queue", {}},
                               {"person", "Go to artist", {}},
                               {"favorite_border", "Add to favourites", {}}});
        });
    }

    Timings timings;
    QElapsedTimer clock;
    clock.start();
    if (bench) {
        // Two phases: a brisk wheel-like scroll (60 px a frame, 3600 px/s) then a fling (240 px a frame).
        struct Phase {
            const char* name;
            double speed;
            int frames;
        };
        static const Phase phases[] = {{"scroll 60 px/frame", 60, 300}, {"fling 240 px/frame", 240, 200}};
        static int phase = -1;
        static int frame = 0;
        QObject::connect(&window, &QQuickWindow::frameSwapped, &window, [&] {
            std::lock_guard lock(timings.mutex);
            if (phase >= 0) timings.swaps.push_back(clock.nsecsElapsed());
        }, Qt::DirectConnection);
        QObject::connect(&window, &QQuickWindow::afterSynchronizing, &window, [&] {
            std::lock_guard lock(timings.mutex);
            if (phase >= 0 && timings.animatedAt > 0) timings.guiWork.push_back(clock.nsecsElapsed() - timings.animatedAt);
        }, Qt::DirectConnection);
        QObject::connect(&window, &QQuickWindow::afterAnimating, &window, [&] {
            if (phase < 0) return;
            {
                std::lock_guard lock(timings.mutex);
                timings.animatedAt = clock.nsecsElapsed();
            }
            list->scrollTo(list->offset() + phases[phase].speed);
            grid->scrollTo(grid->offset() + phases[phase].speed / 2);
            window.update();
            if (++frame < phases[phase].frames) return;
            std::vector<qint64> swaps, work;
            {
                std::lock_guard lock(timings.mutex);
                swaps.swap(timings.swaps);
                work.swap(timings.guiWork);
            }
            report(phases[phase].name, swaps, work);
            std::printf("  list at row %d, %d rows built; grid at row %d, %d tiles built\n",
                        static_cast<int>(list->offset() / list->rowHeight()), list->createdCount(),
                        static_cast<int>(grid->offset() / grid->metrics().stride), grid->createdCount());
            frame = 0;
            if (++phase == 2) QTimer::singleShot(0, &app, &QCoreApplication::quit);
        });
        QTimer::singleShot(1200, &window, [&] {
            list->scrollTo(0);
            grid->scrollTo(0);
            phase = 0;
            window.update();
        });
    }

    if (!capture.isEmpty()) {
        QTimer::singleShot(1800, &window, [&] {
            window.grabWindow().save(capture);
            if (!bench) app.quit();
        });
    }
    return app.exec();
}
