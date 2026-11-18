// SPDX-License-Identifier: AGPL-3.0-or-later
// Visual check for the Album page as an opened jewel case and booklet spread, inside the real shell, on a made-up
// album whose cover is a file in ~/.cache/apollo/covers (read only). Nothing plays: the player only records.
// Usage: apollo-demo-album-case [--capture out.png] [--album N] [--width W] [--playing] [--lift MS]
//                               [--flight] [--at MS]
//   --album N    album N (3 has two discs, 4 a long title)
//   --width W    the shell is at most W px wide (the headless output fills the window to its own size)
//   --playing    the album's second song is playing, so the tray disc turns and its tile is lit
//   --lift MS    plays the second song once loaded and captures MS later, with the disc rising out of the tray
//                (Now Playing is kept shut for this)
//   --flight     the case flies in from a shelf slot at the bottom left; capture at --at
//   --at MS      when to capture (default 2200)
#include <QDir>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QTimer>
#include <algorithm>
#include <clocale>
#include <fstream>
#include <functional>
#include <iterator>
#include <thread>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/server_cover_loader.hpp"
#include "apollo/ui/cd/case_flight.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/album_page.hpp"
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

/// One made-up artist's albums; cover ids are file paths. Answers after a short pause, like a server.
class DemoApi : public SubsonicApi {
public:
    explicit DemoApi(QStringList covers) : covers_(std::move(covers)) {}

    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int offset) override {
        if (offset > 0) return {};
        std::vector<Album> page;
        for (int i = 0; i < 12; ++i) page.push_back(album(i));
        return page;
    }
    AlbumWithSongs getAlbum(const std::string& id) override {
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        const int n = std::stoi(id.substr(2));
        const Album a = album(n);
        std::vector<Song> songs;
        const int discs = n == 3 ? 2 : 1;
        for (int disc = 1; disc <= discs; ++disc) {
            for (int t = 1; t <= 7; ++t) {
                const int k = n * 31 + disc * 11 + t;
                songs.push_back(Song{.id = id + "-" + std::to_string(disc) + "-" + std::to_string(t),
                                     .title = words(k, t == 5 ? 9 : 1 + k % 3),
                                     .artist = t == 3 ? std::optional<std::string>("Guest Singer") : a.artist,
                                     .artistId = a.artistId, .album = a.name, .albumId = a.id, .coverArt = a.coverArt,
                                     .durationSec = 140 + (k * 37) % 260, .track = t, .discNumber = disc,
                                     .suffix = "flac", .samplingRate = 44100, .bitDepth = 16, .starred = t == 4,
                                     .userRating = t == 2 ? std::optional<int>(4) : std::nullopt});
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

    Album album(int i) const {
        std::optional<std::string> cover;
        if (!covers_.isEmpty()) cover = covers_[(i * 5 + 3) % covers_.size()].toStdString();
        return Album{.id = "al" + std::to_string(i), .name = i == 4 ? words(i, 11) : words(i, 1 + i % 3),
                     .artist = "Artist " + std::to_string(i / 3), .artistId = "ar" + std::to_string(i / 3),
                     .coverArt = cover, .year = 1990 + i, .songCount = 7, .userRating = 3};
    }

private:
    QStringList covers_;
};

class DemoPlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>& songs, int index) override {
        s.queue = songs;
        s.index = index;
        s.playing = true;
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

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    const QStringList args = app.arguments();
    auto value = [&](const char* flag) {
        const qsizetype at = args.indexOf(QLatin1StringView(flag));
        return at >= 0 && at + 1 < args.size() ? args[at + 1] : QString();
    };
    const QString capture = value("--capture");
    const int albumNumber = value("--album").isEmpty() ? 3 : value("--album").toInt();
    const int width = value("--width").isEmpty() ? 100000 : value("--width").toInt();
    const int lift = value("--lift").toInt();
    const bool flight = args.contains("--flight");
    const int at = value("--at").isEmpty() ? 2200 : value("--at").toInt();

    QStringList covers;
    for (const QFileInfo& file :
         QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"*.jpg"}, QDir::Files, QDir::Name)) {
        covers << file.absoluteFilePath();
    }

    DemoApi api(covers);
    ServerCoverLoader loader(api, nullptr, {}, [](const std::string& url) { return readFile(url); });
    services::Executor work(2);
    LibraryData library(api, work);
    DemoPlayer player;
    const std::string albumId = "al" + std::to_string(albumNumber);
    if (args.contains("--playing")) {
        player.s.queue = api.getAlbum(albumId).songs;
        player.s.index = 1;
        player.s.playing = true;
    }
    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, false);

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(std::min(width, 1280), 820);

    AppShell shell(glass, loader, player, ShellLayout::TopBar);
    shell.setParentItem(window.contentItem());
    // The headless output tiles the window to its full size, so a narrow width is the shell's, not the window's.
    auto size = [&] {
        const QSizeF room = window.contentItem()->size();
        shell.setSize(QSizeF(std::min(room.width(), static_cast<double>(width)), room.height()));
    };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);

    PageEnv env{.ui = shell.ui(),
                .player = player,
                .api = api,
                .library = library,
                .open = [&shell](const Dest& dest) { shell.open(dest); },
                .back = [&shell] { shell.back(); },
                .notice = [&shell](const QString& text) { shell.showNotice(text); },
                .shell = &shell,
                .flight = shell.flight()};
    shell.setPageFactory(makePages(env));

    window.show();
    size();

    auto openAlbum = [&] { shell.open(Dest{Dest::Kind::Album, QString::fromStdString(albumId)}); };
    if (flight) {
        // A slot like the Home shelf's centre case, low on the left.
        QTimer::singleShot(400, &window, [&] {
            shell.flight()->launch(api.album(albumNumber), QRectF(120, 600, 220, 194));
            openAlbum();
        });
    } else {
        openAlbum();
    }

    if (lift > 0) {
        QTimer::singleShot(1500, &window, [&] {
            // Pages hang in the item tree (parentItem), not necessarily under QObject parents.
            std::function<AlbumPage*(QQuickItem*)> find = [&](QQuickItem* item) -> AlbumPage* {
                if (auto* page = qobject_cast<AlbumPage*>(item)) return page;
                for (QQuickItem* child : item->childItems()) {
                    if (AlbumPage* page = find(child)) return page;
                }
                return nullptr;
            };
            if (AlbumPage* page = find(window.contentItem())) {
                env.shell = nullptr;  // keeps Now Playing shut so the lift shows
                page->play(1);
            }
        });
    }
    if (!capture.isEmpty()) {
        QTimer::singleShot(lift > 0 ? 1500 + lift : at, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
