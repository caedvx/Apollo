// SPDX-License-Identifier: AGPL-3.0-or-later
// The shell with the real queue drawer and Now Playing, a fake player holding 30 songs (the 15th playing) and covers
// read from ~/.cache/apollo/covers, for GPU captures.
// Usage: apollo-demo-now-playing [--capture FILE] [--queue] [--now-playing] [--lyrics] [--empty] [--spread]
//          [--paused] [--filled] [--next-album MS] [--style liquid|balanced|frosted]
// --empty leaves the queue at its last song, to see "Nothing queued". --spread picks the Spread layout, --filled
// a window filling the screen, --next-album skips to the next album after MS, to catch the case swap.
#include <QDir>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <clocale>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/player/now_playing_layout.hpp"
#include "apollo/ui/scene/image.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

/// Does what it's asked at once, so clicks in a capture script show their effect.
class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override { emit notice(QStringLiteral("Mixing from this song")); }
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {
        s.playing = !s.playing;
        emit stateChanged();
    }
    void next() override { jumpTo(s.index + 1); }
    void previous() override { jumpTo(s.index - 1); }
    void seek(std::int64_t ms) override {
        s.positionMs = ms;
        emit stateChanged();
    }
    void jumpTo(int index) override {
        if (index < 0 || index >= static_cast<int>(s.queue.size())) return;
        s.index = index;
        s.positionMs = 0;
        s.durationMs = s.queue[static_cast<std::size_t>(index)].durationSec.value_or(0) * 1000LL;
        emit stateChanged();
    }
    void setVolume(int percent) override {
        s.volume = percent;
        emit stateChanged();
    }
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

std::vector<Song> thirtySongs() {
    const char* titles[] = {"Northern Lights", "Paper Boats", "Glasshouse", "Low Tide", "Saturn Return",
                            "Static Bloom", "Night Ferry", "Copper Sky", "Lantern", "Undertow",
                            "Slow Orbit", "Marigold", "Afterglow (Extended Version With A Long Name)", "Fieldnotes",
                            "Halcyon", "Come Together", "Driftwood", "Blue Hour", "Small Hours", "Tessellate",
                            "Signal Fire", "Overpass", "Kite String", "Hollow Moon", "Petrichor", "Ember",
                            "Satellite Heart", "Quiet Engine", "Tidewater", "Last Light"};
    const char* artists[] = {"Aurora Fields", "The Long Weekend", "Mara Velez", "Sundial", "Ostrava", "Kit Harlow"};
    QDir dir(QDir::homePath() + QStringLiteral("/.cache/apollo/covers"));
    const QStringList files = dir.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    std::vector<Song> songs;
    for (int i = 0; i < 30; ++i) {
        Song song{.id = "s" + std::to_string(i), .title = titles[i], .artist = artists[i % 6],
                  .album = std::string("Album ") + char('A' + i / 3), .albumId = std::string("a") + char('A' + i / 3),
                  .durationSec = 150 + (i * 37) % 180};
        // Three songs per album, so neighbours share a cover as on a real album.
        if (!files.isEmpty()) song.coverArt = dir.filePath(files[(i / 3 * 7) % files.size()]).toStdString();
        songs.push_back(song);
    }
    songs[15].starred = true;
    songs[15].userRating = 4;
    return songs;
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
    const QString style = value("--style");
    glass.set(style == "liquid" ? GlassStyle::Liquid : style == "frosted" ? GlassStyle::Frosted : GlassStyle::Balanced, false);

    FakePlayer player;
    player.s.queue = thirtySongs();
    player.s.index = has("--empty") ? 29 : 15;
    player.s.playing = !has("--paused");
    player.s.positionMs = 74'000;
    player.s.durationMs = player.s.queue[static_cast<std::size_t>(player.s.index)].durationSec.value_or(0) * 1000LL;
    player.s.mixSeed = "Halcyon";
    services::AudioPath path;
    path.fileRate = 44100;
    path.deviceRate = 44100;
    path.fileBits = 16;
    player.s.path = path;
    FileCovers covers;

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);

    AppShell shell(glass, covers, player, ShellLayout::TopBar);
    shell.setParentItem(window.contentItem());
    auto size = [&] { shell.setSize(window.contentItem()->size()); };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);

    // Pages are still placeholders here: fill them with a cover so the drawer's glass has something to bend.
    const std::string pageArt = *player.s.queue[3].coverArt;
    shell.setPageFactory([&covers, art = QString::fromStdString(pageArt)](const Dest& dest, QQuickItem* parent) -> Page* {
        Page* page = placeholderPages()(dest, parent);
        auto* image = new Image(page);
        image->setZ(-1);
        auto fill = [image, page] { image->setSize(page->size()); };
        QObject::connect(page, &QQuickItem::widthChanged, image, fill);
        QObject::connect(page, &QQuickItem::heightChanged, image, fill);
        auto show = [&covers, image, art] { image->setImage(covers.get(art, 1200)); };
        QObject::connect(&covers, &CoverLoader::loaded, image, show);
        show();
        return page;
    });

    if (has("--queue")) shell.setQueueOpen(true);
    if (has("--now-playing")) shell.setNowPlaying(true);
    if (has("--lyrics")) shell.setLyrics(true, false);
    if (has("--spread")) shell.setNowPlayingLayout(NowPlayingLayout::Spread);
    if (has("--filled")) shell.setWindowFilled(true);
    if (const QString at = value("--next-album"); !at.isEmpty()) {
        QTimer::singleShot(at.toInt(), &player, [&player] { player.jumpTo((player.s.index / 3 + 1) * 3); });
    }

    window.show();
    size();
    if (const QString capture = value("--capture"); !capture.isEmpty()) {
        QTimer::singleShot(1800, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
