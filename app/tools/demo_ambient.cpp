// SPDX-License-Identifier: AGPL-3.0-or-later
// Visual check for the ambient cover: the playing cover blurred behind the app, a glass bar reading it, a sharp copy
// of the cover for comparison, and the shell's top scroll-edge shade. Covers load through ServerCoverLoader, with
// the "server" being local files.
// Usage: apollo-demo-ambient [--capture out.png [--capture-at MS]] [--cover a.jpg] [--cover2 b.jpg --switch-at MS]
//                            [--dim 0.46] [--blur 56] [--size WxH]
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>
#include <fstream>
#include <iterator>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/ui/ambient/ambient_cover.hpp"
#include "apollo/ui/ambient/vertical_gradient.hpp"
#include "apollo/ui/art/server_cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/scene/image.hpp"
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

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    QString capture, cover, cover2;
    int switchAt = -1;
    int captureAt = 1500;
    double dim = 0.46, blur = 56;
    QSize size(1280, 820);
    const QStringList args = app.arguments();
    for (qsizetype i = 1; i + 1 < args.size(); ++i) {
        if (args[i] == "--capture") capture = args[i + 1];
        if (args[i] == "--cover") cover = args[i + 1];
        if (args[i] == "--cover2") cover2 = args[i + 1];
        if (args[i] == "--switch-at") switchAt = args[i + 1].toInt();
        if (args[i] == "--capture-at") captureAt = args[i + 1].toInt();
        if (args[i] == "--dim") dim = args[i + 1].toDouble();
        if (args[i] == "--blur") blur = args[i + 1].toDouble();
        if (args[i] == "--size") {
            const QStringList wh = args[i + 1].split('x');
            if (wh.size() == 2) size = QSize(wh[0].toInt(), wh[1].toInt());
        }
    }
    if (cover.isEmpty()) {
        const QFileInfoList found = QDir(QDir::homePath() + "/.cache/apollo/covers").entryInfoList({"*.jpg"}, QDir::Files, QDir::Name);
        if (!found.isEmpty()) cover = found.front().absoluteFilePath();
    }

    FileApi api;
    ServerCoverLoader covers(api, nullptr, {}, [](const std::string& url) { return readFile(url); });
    GlassPrefs prefs;
    prefs.set(GlassStyle::Balanced, false);

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(size);
    QQuickItem* root = window.contentItem();
    const QSizeF full(size);

    // The shell's layers: the art, the pages over it, the chrome over both.
    auto* scene = new QQuickItem(root);
    scene->setSize(full);
    auto* art = new QQuickItem(scene);
    art->setSize(full);
    auto* pages = new QQuickItem(scene);
    pages->setSize(full);
    auto* chrome = new QQuickItem(root);
    chrome->setSize(full);
    Backdrop ambientBackdrop(art, pages);
    Backdrop chromeBackdrop(scene, chrome);
    UiContext ui{prefs, covers, chromeBackdrop, ambientBackdrop};

    auto* ambient = new AmbientCover(ui, dim, blur, art);
    ambient->setSize(full);
    ambient->setCover(cover);

    // The sharp cover, as a page would show it.
    auto* sharp = new Image(pages);
    sharp->setPosition(QPointF(metrics::GUTTER, 120));
    sharp->setSize(QSizeF(300, 300));
    auto showSharp = [&](const QString& c) {
        const QImage image = covers.get(c, 600);
        if (!image.isNull()) sharp->setImage(image);
    };
    QObject::connect(&covers, &CoverLoader::loaded, &window, [&](const QString& c) {
        if (c == cover) showSharp(c);
    });
    showSharp(cover);
    auto* heading = new Text("Ambient cover", type::display(), colors::OnBg, pages);
    heading->setPosition(QPointF(metrics::GUTTER + 330, 120));
    auto* detail = new Text(QStringLiteral("dim %1 · blur %2 dp · scale 1.35").arg(dim).arg(blur), type::num(), colors::OnBgMuted, pages);
    detail->setPosition(QPointF(metrics::GUTTER + 330, 158));

    auto* card = new Glass(ambientBackdrop, prefs, GlassKind::Card, 14, pages);
    card->setPosition(QPointF(metrics::GUTTER + 330, 200));
    card->setSize(QSizeF(360, 120));
    auto* cardText = new Text("Glass on the page reads the art alone", type::body(), colors::OnBg, card);
    cardText->setPosition(QPointF(20, 20));

    // The shell's top scroll-edge shade (AppShell).
    auto* edge = new VerticalGradient({{0, QColor::fromRgbF(0, 0, 0, 0.78f)}, {0.7, QColor::fromRgbF(0, 0, 0, 0.45f)}, {1, Qt::transparent}}, chrome);
    edge->setSize(QSizeF(full.width(), 80));

    auto* bar = new Glass(chromeBackdrop, prefs, GlassKind::Panel, 36, chrome);
    bar->setPosition(QPointF(160, full.height() - 84 - 24));
    bar->setSize(QSizeF(full.width() - 320, 84));
    auto* title = new Text(QFileInfo(cover).completeBaseName(), type::body(), colors::OnBg, bar);
    title->setPosition(QPointF(32, 22));
    auto* sub = new Text("Floating chrome over the ambient", type::detail(), colors::OnBgMuted, bar);
    sub->setPosition(QPointF(32, 44));

    // Follow the window (the capture output may tile it to another size).
    auto layout = [&] {
        const QSizeF now(window.width(), window.height());
        for (QQuickItem* item : {scene, art, pages, chrome, static_cast<QQuickItem*>(ambient)}) item->setSize(now);
        edge->setWidth(now.width());
        bar->setPosition(QPointF(160, now.height() - 84 - 24));
        bar->setWidth(now.width() - 320);
    };
    QObject::connect(&window, &QWindow::widthChanged, &window, layout);
    QObject::connect(&window, &QWindow::heightChanged, &window, layout);

    window.show();
    if (switchAt >= 0 && !cover2.isEmpty()) {
        covers.get(cover2, 300);  // warm it, as a queue's next cover would be
        QTimer::singleShot(switchAt, Qt::PreciseTimer, &window, [&] { ambient->setCover(cover2); });
    }
    if (!capture.isEmpty()) {
        QTimer::singleShot(captureAt, Qt::PreciseTimer, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
