// SPDX-License-Identifier: AGPL-3.0-or-later
// Visual check for the CD world: jewel cases (shut, turned, open with the disc in the tray), a shelf row of cases at
// different tilts with their floor reflections, a spinning disc, and the case flight from a shelf slot to an album
// page's case. Real covers from ~/.cache/apollo/covers (read only).
// Usage: apollo-demo-cd [--capture out.png] [--scene all|closed|open|shelf|disc|flight|back] [--at MS]
//   --scene  what to show (default all); flight launches from the shelf, back flies home again after landing
//   --at     milliseconds after start to capture (default 1500)
#include <QDir>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/ui/art/server_cover_loader.hpp"
#include "apollo/ui/cd/case_flight.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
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

const char* const NAMES[] = {"Midnight Glass", "Orbit", "Static Velvet", "Hollow Neon", "Paper Silver",
                             "Echoes",         "Summer Atlas", "Ghost Signal", "Ember Tide"};

/// The shelf's unit and stage height for a space, as the shelf sizes them.
struct Shelf {
    float unit;
    double stageHeight;
};
Shelf shelfFor(double width, double roomHeight) {
    const auto unit = static_cast<float>(std::min({roomHeight / (cd::CASE_H * 1.55), width * 0.42 / cd::CASE_W, 460.0 / cd::CASE_H}));
    return {unit, cd::CASE_H * unit * 1.55};
}

/// The shelf's cases around a fractional position, farthest first.
std::vector<cd::StageCase> shelfCases(const std::vector<Album>& albums, double position, float unit) {
    const int centre = static_cast<int>(std::lround(position));
    std::vector<int> order;
    for (int i = std::max(0, centre - 8); i <= std::min(static_cast<int>(albums.size()) - 1, centre + 8); ++i) order.push_back(i);
    std::ranges::sort(order, [&](int a, int b) { return std::abs(a - position) > std::abs(b - position); });
    std::vector<cd::StageCase> cases;
    for (int i : order) {
        const Album& a = albums[static_cast<size_t>(i)];
        cases.push_back({QString::fromStdString(a.id), QString::fromStdString(a.coverArt.value_or("")), cd::spineLabel(a),
                         cd::CasePose::shelf(static_cast<float>(i - position), unit)});
    }
    return cases;
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    QString capture;
    QString sceneName = QStringLiteral("all");
    int at = 1500;
    const QStringList args = app.arguments();
    for (qsizetype i = 1; i + 1 < args.size(); ++i) {
        if (args[i] == "--capture") capture = args[i + 1];
        if (args[i] == "--scene") sceneName = args[i + 1];
        if (args[i] == "--at") at = args[i + 1].toInt();
    }

    QStringList covers;
    for (const QFileInfo& file : QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"*.jpg"}, QDir::Files, QDir::Name)) {
        covers << file.absoluteFilePath();
    }
    std::vector<Album> albums;
    for (int i = 0; i < 24; ++i) {
        std::optional<std::string> cover;
        if (!covers.isEmpty() && i != 5) cover = covers[(i * 7) % covers.size()].toStdString();
        albums.push_back(Album{.id = "al" + std::to_string(i), .name = NAMES[i % 9], .artist = "Artist " + std::to_string(i / 3),
                               .coverArt = cover, .year = 1970 + i});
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

    auto label = [&](const QString& text, double x, double y) {
        auto* t = new Text(text, type::label(), colors::OnBgMuted, scene);
        t->setPosition(QPointF(x, y));
    };
    auto* spin = new cd::DiscSpin(&app, true);

    const bool all = sceneName == "all";
    std::vector<cd::JewelCase*> cases;
    cd::CaseStage* stage = nullptr;
    cd::CaseFlight* flight = nullptr;
    cd::JewelCase* pageCase = nullptr;

    if (all) {
        // Top row: shut facing, shut turned, open with its disc; then a disc; then the shelf underneath.
        const double yaws[] = {0, -24, 14};
        for (int i = 0; i < 3; ++i) {
            auto* c = new cd::JewelCase(ui, scene);
            c->setAlbum(albums[static_cast<size_t>(i * 4 + 1)]);
            c->setYaw(yaws[i]);
            c->setPosition(QPointF(40 + i * 220, 50));
            c->setSize(QSizeF(170, 150));
            cases.push_back(c);
            label(i == 0 ? "shut" : QStringLiteral("yaw %1").arg(yaws[i]), 40 + i * 220, 24);
        }
        auto* open = new cd::JewelCase(ui, scene);
        open->setAlbum(albums[2]);
        open->setFitOpen(true);
        open->setTrayDisc(true);
        open->setDiscSpin(spin);
        open->setLidOpen(1);
        open->setPosition(QPointF(690, 50));
        open->setSize(QSizeF(330, 150));
        label("open, disc in tray", 690, 24);
        auto* disc = new cd::Disc(ui, scene);
        disc->setCover(QString::fromStdString(albums[3].coverArt.value_or("")));
        disc->setPrint(QString::fromStdString(albums[3].name));
        disc->setSpin(spin);
        disc->setPosition(QPointF(1060, 40));
        disc->setSize(QSizeF(180, 180));
        label("disc", 1060, 24);
        auto* half = new cd::JewelCase(ui, scene);
        half->setAlbum(albums[7]);
        half->setFitOpen(true);
        half->setLidOpen(0.45);
        half->setPosition(QPointF(40, 250));
        half->setSize(QSizeF(240, 106));
        label("lid 0.45", 40, 230);

        stage = new cd::CaseStage(ui, scene);
        const Shelf shelf = shelfFor(1280, 820 - 380 - 40);
        stage->setPosition(QPointF(0, 380));
        stage->setSize(QSizeF(1280, shelf.stageHeight));
        stage->setCamera(cd::ShelfCamera::forStage(1280, shelf.unit));
        stage->setCases(shelfCases(albums, 9.35, shelf.unit));
        label("shelf at 9.35", 40, 370);
    } else if (sceneName == "closed" || sceneName == "open") {
        auto* c = new cd::JewelCase(ui, scene);
        c->setAlbum(albums[1]);
        if (sceneName == "open") {
            c->setFitOpen(true);
            c->setTrayDisc(true);
            c->setDiscSpin(spin);
            c->lidTo(1);
            c->setPosition(QPointF(140, 160));
            c->setSize(QSizeF(1000, 440));
        } else {
            c->setYaw(18);
            c->setPosition(QPointF(390, 160));
            c->setSize(QSizeF(500, 440));
        }
        cases.push_back(c);
    } else if (sceneName == "disc") {
        auto* disc = new cd::Disc(ui, scene);
        disc->setCover(QString::fromStdString(albums[3].coverArt.value_or("")));
        disc->setPrint(QString::fromStdString(albums[3].name));
        disc->setPlaying(true);
        disc->setPosition(QPointF(390, 110));
        disc->setSize(QSizeF(500, 500));
        for (int i = 0; i < 4; ++i) {
            auto* small = new cd::Disc(ui, scene);
            small->setCover(QString::fromStdString(albums[static_cast<size_t>(i + 8)].coverArt.value_or("")));
            small->setSpins(false);
            small->setPosition(QPointF(960, 120 + i * 130));
            small->setSize(QSizeF(110, 110));
        }
        auto* tiny = new cd::Disc(ui, scene);
        tiny->setCover(QString::fromStdString(albums[3].coverArt.value_or("")));
        tiny->setSpin(disc->spin());
        tiny->setPosition(QPointF(200, 300));
        tiny->setSize(QSizeF(46, 46));
    } else {
        // shelf, flight, back: the shelf across the bottom, an album page's open case at the top right.
        const Shelf shelf = shelfFor(1280, 820 - 300 - 40);
        stage = new cd::CaseStage(ui, scene);
        stage->setPosition(QPointF(0, 300));
        stage->setSize(QSizeF(1280, shelf.stageHeight));
        const cd::ShelfCamera camera = cd::ShelfCamera::forStage(1280, shelf.unit);
        stage->setCamera(camera);
        const double position = sceneName == "shelf" ? 9.35 : 9;
        stage->setCases(shelfCases(albums, position, shelf.unit));
        if (sceneName != "shelf") {
            pageCase = new cd::JewelCase(ui, scene);
            const Album& album = albums[9];
            pageCase->setAlbum(album);
            pageCase->setFitOpen(true);
            pageCase->setTrayDisc(true);
            pageCase->setDiscSpin(spin);
            pageCase->setPosition(QPointF(760, 40));
            pageCase->setSize(QSizeF(480, 211));
            flight = new cd::CaseFlight(ui, root);
            flight->setSize(QSizeF(window.width(), window.height()));
            auto hide = [=] {
                const QString id = QString::fromStdString(album.id);
                pageCase->setOpacity(flight->hidesOnPage(id) ? 0 : 1);
                std::vector<cd::StageCase> now = stage->cases();
                for (auto& c : now) c.hidden = flight->hidesOnShelf(c.key);
                stage->setCases(std::move(now));
            };
            QObject::connect(flight, &cd::CaseFlight::changed, flight, hide);
            QTimer::singleShot(300, &window, [=] {
                const QRectF slot = camera.bounds(cd::CasePose::shelf(0, shelf.unit)).translated(stage->mapToScene(QPointF()));
                flight->launch(album, slot);
                flight->attachPage(QString::fromStdString(album.id), pageCase, spin);
                flight->setTarget(QString::fromStdString(album.id), pageCase->sceneBox());
            });
            if (sceneName == "back") {
                QObject::connect(flight, &cd::CaseFlight::changed, flight, [=] {
                    if (!flight->active() && flight->landed() && flight->opening()) {
                        QTimer::singleShot(200, flight, [=] { flight->returnFrom(QString::fromStdString(album.id)); });
                    }
                });
            }
        }
    }

    auto layout = [&] {
        const QSizeF size(window.width(), window.height());
        scene->setSize(size);
        ground->setSize(size);
    };
    QObject::connect(&window, &QWindow::widthChanged, &window, layout);
    QObject::connect(&window, &QWindow::heightChanged, &window, layout);
    layout();
    window.show();

    if (!capture.isEmpty()) {
        QTimer::singleShot(at, &window, [&] {
            if (flight) std::printf("flight %s active=%d opening=%d\n", qPrintable(flight->describe()), flight->active(), flight->opening());
            std::printf("disc angle %.1f\n", spin->angle());
            std::fflush(stdout);
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
