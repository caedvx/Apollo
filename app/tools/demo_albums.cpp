// SPDX-License-Identifier: AGPL-3.0-or-later
// Visual check for the Home and Album pages inside the real shell, on a made-up library of 400 albums whose
// covers are the files in ~/.cache/apollo/covers (read only). Nothing plays: the player only records.
// Usage: apollo-demo-albums [--capture out.png] [--album N] [--scroll Y] [--width W] [--fail] [--playing]
//   --album N    opens album N (album 3 has two discs) instead of staying on Home
//   --scroll Y   scrolls the page down Y px before the capture
//   --fail       the server refuses everything (error states)
//   --playing    the album's second song is the playing one
#include <QDir>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>
#include <fstream>
#include <iterator>
#include <thread>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/server_cover_loader.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/album_page.hpp"
#include "apollo/ui/pages/home_page.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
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
    const QString album = value("--album");
    const double scroll = value("--scroll").toDouble();
    const double width = value("--width").toDouble();

    QStringList covers;
    for (const QFileInfo& file :
         QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"*.jpg"}, QDir::Files, QDir::Name)) {
        covers << file.absoluteFilePath();
    }

    DemoApi api(covers, args.contains("--fail"));
    ServerCoverLoader loader(api, nullptr, {}, [](const std::string& url) { return readFile(url); });
    services::Executor work(2);
    LibraryData library(api, work);
    DemoPlayer player;
    if (args.contains("--playing")) {
        player.s.queue = api.getAlbum("al" + (album.isEmpty() ? std::string("0") : album.toStdString())).songs;
        player.s.index = 1;
    }
    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, false);

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(width > 0 ? static_cast<int>(width) : 1280, 820);

    AppShell shell(glass, loader, player, ShellLayout::TopBar);
    shell.setParentItem(window.contentItem());
    auto size = [&] { shell.setSize(window.contentItem()->size()); };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);

    PageEnv env{.ui = shell.ui(),
                .player = player,
                .api = api,
                .library = library,
                .open = [&shell](const Dest& dest) { shell.open(dest); },
                .back = [&shell] { shell.back(); },
                .notice = [&shell](const QString& text) { shell.showNotice(text); },
                .shell = &shell};
    shell.setPageFactory(makePages(env));
    if (!album.isEmpty()) shell.open(Dest{Dest::Kind::Album, QStringLiteral("al") + album});

    window.show();
    size();

    if (scroll > 0) {
        QTimer::singleShot(1200, &window, [&] {
            for (QQuickItem* item : window.contentItem()->findChildren<QQuickItem*>()) {
                if (auto* view = qobject_cast<ScrollView*>(item); view && view->isVisible() && view->opacity() > 0) {
                    view->scrollTo(scroll);
                }
            }
        });
    }
    if (!capture.isEmpty()) {
        // A refused load is tried three times (0.8 s, then 1.6 s apart) before the page gives up.
        QTimer::singleShot(args.contains("--fail") ? 5000 : 2200, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
