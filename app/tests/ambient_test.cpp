// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QQuickItem>

#include "apollo/ui/ambient/ambient_cover.hpp"
#include "apollo/ui/ambient/backdrop_art.hpp"
#include "apollo/ui/ambient/blur.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo::ui;

namespace {

void pump(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
}

class SolidCovers : public CoverLoader {
public:
    QImage get(const QString&, int sizePx) override {
        QImage image(sizePx, sizePx, QImage::Format_RGB32);
        image.fill(Qt::green);
        return image;
    }
};

}  // namespace

TEST_CASE("blur sigma follows the old UI toolkit's blur(radius)", "[ambient]") {
    REQUIRE(blur::sigmaForRadius(0) == 0);
    REQUIRE(blur::sigmaForRadius(80) == Catch::Approx(46.688));
    // The shell: 56 dp over a 300 px cover filling 1280x820, so the cover is magnified 1280/300.
    REQUIRE(blur::sourceSigma({1280, 820}, {300, 300}, 56, 1) == Catch::Approx((0.57735 * 56 + 0.5) * 300 / 1280));
    // At 2x the blur is the same size on screen, give or take Skia's half pixel.
    REQUIRE(blur::sourceSigma({1280, 820}, {300, 300}, 56, 2) == Catch::Approx((0.57735 * 112 + 0.5) / 2 * 300 / 1280));
    REQUIRE(blur::sourceSigma({}, {300, 300}, 56, 1) == 0);
}

TEST_CASE("the blur keeps flat colour flat and spreads a point", "[ambient]") {
    QImage flat(64, 64, QImage::Format_RGB32);
    flat.fill(QColor(200, 100, 50));
    const QImage blurred = blur::gaussian(flat, 3);
    REQUIRE(blurred.size() == flat.size());
    REQUIRE(blurred.pixelColor(0, 0) == QColor(200, 100, 50));  // clamped edges: no dark rim
    REQUIRE(blurred.pixelColor(32, 32) == QColor(200, 100, 50));

    QImage dot(41, 41, QImage::Format_RGB32);
    dot.fill(Qt::black);
    dot.setPixelColor(20, 20, Qt::white);
    const QImage spread = blur::gaussian(dot, 2);
    REQUIRE(spread.pixelColor(20, 20).red() < 255);
    REQUIRE(spread.pixelColor(22, 20).red() > 0);
    REQUIRE(spread.pixelColor(22, 20).red() == spread.pixelColor(20, 22).red());

    // Heavy blurs run on a smaller copy.
    QImage big(300, 300, QImage::Format_RGB32);
    big.fill(Qt::blue);
    const QImage small = blur::gaussian(big, 12);
    REQUIRE(small.width() == 75);
    REQUIRE(small.pixelColor(37, 37) == QColor(Qt::blue));
}

TEST_CASE("only the latest claimant clears the backdrop art", "[ambient]") {
    BackdropArt art;
    int changes = 0;
    QObject::connect(&art, &BackdropArt::changed, [&] { ++changes; });
    int pageA = 0, pageB = 0;
    REQUIRE(art.art("playing") == "playing");
    art.claim(&pageA, "album-a");
    art.claim(&pageB, "album-b");
    REQUIRE(art.art("playing") == "album-b");
    art.release(&pageA);  // A leaves after B arrived: nothing changes
    REQUIRE(art.art("playing") == "album-b");
    art.release(&pageB);
    REQUIRE(art.art("playing") == "playing");
    art.claim(&pageA, {});  // a page without art shows the playing cover
    REQUIRE(art.art("playing") == "playing");
    REQUIRE(changes == 3);
}

TEST_CASE("a new cover crossfades in and the old one leaves", "[ambient]") {
    GlassPrefs prefs;
    SolidCovers covers;
    QQuickItem root;
    auto* art = new QQuickItem(&root);
    auto* host = new QQuickItem(&root);
    Backdrop backdrop(art, host);
    UiContext ui{prefs, covers, backdrop, backdrop};
    AmbientCover ambient(ui, 0.46, 56, art);
    ambient.setSize({400, 300});

    const qsizetype shadeOnly = ambient.childItems().size();
    QQuickItem* shade = ambient.childItems().back();
    ambient.setCover("a");
    REQUIRE(ambient.childItems().size() == shadeOnly + 1);
    QQuickItem* first = ambient.childItems().front();
    REQUIRE(first->opacity() < 1);
    REQUIRE(first->size() == QSizeF(400, 300));
    REQUIRE(first->scale() == Catch::Approx(1.35));
    pump(1100);
    REQUIRE(first->opacity() == Catch::Approx(1));

    ambient.setCover("b");
    REQUIRE(ambient.childItems().size() == shadeOnly + 2);
    REQUIRE(ambient.childItems().front() == first);
    REQUIRE(ambient.childItems().back() == shade);  // the newest layer goes under the shade
    pump(1100);
    REQUIRE(ambient.childItems().size() == shadeOnly + 1);

    ambient.setCover({});
    pump(1100);
    REQUIRE(ambient.childItems().size() == shadeOnly);
}
