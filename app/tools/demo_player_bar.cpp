// SPDX-License-Identifier: AGPL-3.0-or-later
// Visual check for the player bar: wide and compact bars over a cover, Bit-perfect, resampled, an error, nothing
// playing. Usage: apollo-demo-player-bar [--capture out.png] [--covers DIR] [--style liquid|balanced|frosted]
//                                      [--real-controls]
// Until the controls land the stubs draw nothing, so by default outlines stand in for them (demo only).
#include <QDir>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRunnable>
#include <QThreadPool>
#include <QTimer>
#include <clocale>
#include <memory>
#include <vector>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/player/player_bar.hpp"
#include "apollo/ui/scene/image.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

/// Covers from files named "<coverArt>.jpg" in one folder, decoded on the thread pool.
class FileCovers : public CoverLoader {
public:
    explicit FileCovers(QString dir) : dir_(std::move(dir)) {}
    QImage get(const QString& id, int) override {
        if (auto it = cache_.find(id); it != cache_.end()) return *it;
        if (loading_.contains(id)) return {};
        loading_.insert(id);
        const QString path = dir_ + '/' + id;
        QThreadPool::globalInstance()->start(QRunnable::create([this, id, path] {
            QImage image(path);
            QMetaObject::invokeMethod(this, [this, id, image] {
                cache_.insert(id, image);
                emit loaded(id);
            }, Qt::QueuedConnection);
        }));
        return {};
    }

private:
    QString dir_;
    QHash<QString, QImage> cache_;
    QSet<QString> loading_;
};

class FakePlayer : public services::PlayerActions {
public:
    explicit FakePlayer(services::PlayerState s) : s_(std::move(s)) {}
    services::PlayerState state() const override { return s_; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override { s_.playing = !s_.playing; emit stateChanged(); }
    void next() override {}
    void previous() override {}
    void seek(std::int64_t ms) override { s_.positionMs = ms; emit stateChanged(); }
    void jumpTo(int) override {}
    void setVolume(int v) override { s_.volume = v; emit stateChanged(); }

private:
    services::PlayerState s_;
};

services::PlayerState song(const QString& cover, const char* title, const char* artist, std::int64_t pos,
                           std::int64_t dur, bool playing, int fileRate, int deviceRate, int volume = 100) {
    services::PlayerState s;
    Song x;
    x.id = title;
    x.title = title;
    x.artist = artist;
    x.coverArt = cover.toStdString();
    x.starred = fileRate == deviceRate;
    x.userRating = 4;
    s.queue = {x};
    s.index = 0;
    s.playing = playing;
    s.positionMs = pos;
    s.durationMs = dur;
    s.volume = volume;
    services::AudioPath path;
    path.fileRate = fileRate;
    path.deviceRate = deviceRate;
    path.fileBits = 16;
    s.path = path;
    return s;
}

/// Outlines where the (still stubbed) controls are, so the layout can be judged.
void standIns(QQuickItem* bar) {
    for (QQuickItem* item : bar->findChildren<QQuickItem*>()) {
        const bool slider = qobject_cast<ThinSlider*>(item);
        const bool orb = qobject_cast<PlayButton*>(item);
        if (!slider && !orb && !qobject_cast<IconButton*>(item)) continue;
        if (!item->isVisible()) continue;
        auto* mark = new RoundedRect(bar);
        const QRectF r = item->mapRectToItem(bar, item->boundingRect());
        if (slider) {
            mark->setColor(colors::white(0.16));
            mark->setRadius(1.5);
            mark->setPosition(QPointF(r.x(), r.center().y() - 1.5));
            mark->setSize(QSizeF(r.width(), 3));
        } else {
            mark->setColor(orb ? colors::white(0.10) : Qt::transparent);
            mark->setBorder(colors::OutlineStrong, 1);
            mark->setRadius(orb ? r.width() / 2 - 1 : 10);
            mark->setPosition(r.topLeft() + QPointF(orb ? 1 : 0, orb ? 1 : 0));
            mark->setSize(orb ? r.size() - QSizeF(2, 2) : r.size());
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    QString capture;
    QString coverDir = QDir::homePath() + "/.cache/apollo/covers";
    GlassStyle style = GlassStyle::Balanced;
    bool realControls = false;
    const QStringList args = app.arguments();
    for (qsizetype i = 1; i < args.size(); ++i) {
        if (args[i] == "--real-controls") realControls = true;
        if (i + 1 >= args.size()) continue;
        if (args[i] == "--capture") capture = args[i + 1];
        if (args[i] == "--covers") coverDir = args[i + 1];
        if (args[i] == "--style") style = GlassPrefs::parse(args[i + 1].toStdString() == "liquid" ? "Liquid" : args[i + 1] == "frosted" ? "Frosted" : "Balanced");
    }
    QStringList files = QDir(coverDir).entryList({"*.jpg", "*.png"}, QDir::Files, QDir::Name);
    while (files.size() < 4) files << QString();

    GlassPrefs prefs;
    prefs.set(style, false);
    FileCovers covers(coverDir);
    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);
    QQuickItem* root = window.contentItem();

    auto* pages = new QQuickItem(root);
    pages->setSize(QSizeF(1280, 820));
    auto* art = new Image(pages);
    art->setImage(QImage(coverDir + '/' + files[3]));
    art->setSize(QSizeF(1280, 820));
    auto* dim = new RoundedRect(pages);
    dim->setColor(QColor::fromRgbF(0, 0, 0, 0.35f));
    dim->setSize(pages->size());

    auto* chrome = new QQuickItem(root);
    chrome->setSize(QSizeF(1280, 820));
    Backdrop backdrop(pages, chrome);
    UiContext ui{prefs, covers, backdrop, backdrop};

    struct Row {
        services::PlayerState state;
        double width;
        bool compact;
        const char* caption;
    };
    services::PlayerState errored = song(files[2], "Svefn-g-englar", "Sigur Rós", 312'000, 609'000, false, 44100, 44100);
    errored.error = "Couldn't open the output device: hw:CARD=DAC is busy with another program, so playback stopped";
    std::vector<Row> rows{
        {song(files[0], "Come Together", "The Beatles", 74'000, 259'000, true, 44100, 44100), 1240, false,
         "wide · playing · Bit-perfect · queue open"},
        {song(files[1], "A Long Song Title That Keeps Going Past The Space It Has", "An Artist With A Long Name", 5'000,
              201'000, true, 44100, 48000), 1240, false, "wide · Resampled (rate mismatch)"},
        {errored, 1240, false, "wide · paused · player error"},
        {song(files[0], "Come Together", "The Beatles", 74'000, 259'000, true, 44100, 44100, 40), 760, true,
         "compact · volume 40"},
        {services::PlayerState{}, 1240, false, "nothing playing"},
    };
    std::vector<std::unique_ptr<FakePlayer>> players;
    std::vector<PlayerBar*> bars;
    double y = 26;
    for (const Row& row : rows) {
        auto* caption = new Text(row.caption, type::label(), colors::OnBg, chrome);
        caption->setPosition(QPointF(28, y));
        y += 18;
        auto* glass = new Glass(backdrop, prefs, GlassKind::Panel, 36, chrome);
        glass->setPosition(QPointF(20, y));
        glass->setSize(QSizeF(row.width, metrics::PLAYER_BAR));
        players.push_back(std::make_unique<FakePlayer>(row.state));
        auto* bar = new PlayerBar(ui, *players.back(), glass);
        bar->setSize(glass->size());
        bar->setCompact(row.compact);
        bar->setQueueOpen(bars.empty());
        bars.push_back(bar);
        y += metrics::PLAYER_BAR + 22;
    }

    window.show();
    if (!realControls) QTimer::singleShot(900, &window, [&] { for (auto* bar : bars) standIns(bar); });
    if (!capture.isEmpty()) {
        QTimer::singleShot(1600, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
