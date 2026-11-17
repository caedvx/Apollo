// SPDX-License-Identifier: AGPL-3.0-or-later
// The shell on Now Playing with the lyrics tab open, a fake player and lyrics read from the app's caches
// (~/.cache/apollo/word-lyrics, then ~/.cache/apollo/lyrics), for GPU captures. The clock stands still at --at
// (ms, as the player would report it) unless --play.
// Usage: apollo-demo-lyrics [--capture FILE] [--song ID] [--at MS] [--play] [--expanded] [--spread] [--queue]
//          [--unsynced] [--no-words] [--none] [--style liquid|balanced|frosted]
// --unsynced drops every timing, --no-words only the word timings; --none asks for a song without lyrics.
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <clocale>
#include <nlohmann/json.hpp>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/lyrics/lyrics_feed.hpp"
#include "apollo/ui/player/now_playing.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {
        s.playing = !s.playing;
        emit stateChanged();
    }
    void next() override {}
    void previous() override {}
    void seek(std::int64_t ms) override {
        s.positionMs = ms;
        emit stateChanged();
    }
    void jumpTo(int) override {}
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

std::optional<nlohmann::json> readJson(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
    nlohmann::json json = nlohmann::json::parse(file.readAll().toStdString(), nullptr, false);
    if (json.is_discarded()) return std::nullopt;
    return json;
}

/// The caches as the app leaves them: word lyrics ({"status": "READY", "lyrics": …}) win over line lyrics (either
/// {"lyrics": …, "final": …} or bare). Runs on the feed's worker, like the real source.
class CacheSource : public lyrics::LyricsSource {
public:
    bool unsynced = false;
    bool noWords = false;

    std::optional<Lyrics> lyrics(const Song& song) override {
        const QString dir = QDir::homePath() + QStringLiteral("/.cache/apollo/");
        const QString id = QString::fromStdString(song.id);
        std::optional<Lyrics> found;
        if (auto words = readJson(dir + "word-lyrics/" + id + ".json"); words && !noWords && words->contains("lyrics")) {
            found = words->at("lyrics").get<Lyrics>();
        } else if (auto lines = readJson(dir + "lyrics/" + id + ".json")) {
            found = (lines->contains("lyrics") ? lines->at("lyrics") : *lines).get<Lyrics>();
        }
        if (found && unsynced) {
            found->synced = false;
            for (LyricLine& line : found->lines) {
                line.startMs.reset();
                line.words.reset();
            }
        }
        return found;
    }
};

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

    QDir covers(QDir::homePath() + QStringLiteral("/.cache/apollo/covers"));
    const QStringList files = covers.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    std::string songId = has("--none") ? "no-such-song" : value("--song").toStdString();
    if (songId.empty()) songId = "06hQzqAVtJ3OxZzAZuDLMH";

    FakePlayer player;
    Song song{.id = songId, .title = "Rainy Day Song", .artist = "Demo Artist", .album = "Demo Album", .durationSec = 214};
    if (!files.isEmpty()) song.coverArt = covers.filePath(files[11 % files.size()]).toStdString();
    player.s.queue = {song};
    for (int i = 0; i < 8; ++i) {
        Song next{.id = "q" + std::to_string(i), .title = "Queued song " + std::to_string(i + 1), .artist = "Demo Artist",
                  .durationSec = 180 + i * 11};
        if (!files.isEmpty()) next.coverArt = covers.filePath(files[(i * 5 + 3) % files.size()]).toStdString();
        player.s.queue.push_back(next);
    }
    player.s.index = 0;
    player.s.playing = has("--play");
    player.s.positionMs = value("--at").isEmpty() ? 23'500 : value("--at").toLongLong();
    player.s.durationMs = 214'000;
    player.s.volume = 80;
    FileCovers coverLoader;

    auto source = std::make_unique<CacheSource>();
    source->unsynced = has("--unsynced");
    source->noWords = has("--no-words");
    lyrics::LyricsFeed feed(std::move(source));

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);

    AppShell shell(glass, coverLoader, player, ShellLayout::TopBar);
    shell.setParentItem(window.contentItem());
    auto size = [&] { shell.setSize(window.contentItem()->size()); };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);
    shell.setLyricsFeed(&feed);
    shell.setNowPlayingLayout(has("--spread") ? NowPlayingLayout::Spread : NowPlayingLayout::Card);
    shell.setNowPlaying(true);
    if (!has("--queue")) shell.setLyrics(true, false);

    window.show();
    size();
    // Expanding a moment after the lyrics are in shows the real fade-through.
    if (has("--expanded")) QTimer::singleShot(700, &shell, [&] { shell.setLyrics(true, true); });
    if (const QString capture = value("--capture"); !capture.isEmpty()) {
        QTimer::singleShot(2'200, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
