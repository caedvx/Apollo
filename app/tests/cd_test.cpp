// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QQuickItem>
#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <vector>

#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/cd/case_flight.hpp"
#include "apollo/ui/cd/case_geometry.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;
using namespace apollo::ui::cd;
using Catch::Approx;

namespace {

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

struct Ui {
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    QQuickItem* pages = new QQuickItem(&root);
    QQuickItem* chrome = new QQuickItem(&root);
    Backdrop backdrop{pages, chrome};
    UiContext context{prefs, covers, backdrop, backdrop};
};

constexpr float PI = std::numbers::pi_v<float>;

std::vector<FaceKind> visible(const ShelfCamera& camera, const CasePose& pose) {
    std::vector<FaceKind> out;
    for (const Face& f : facesFor(pose)) {
        if (camera.facing(f, pose)) out.push_back(f.kind);
    }
    return out;
}

bool has(const std::vector<FaceKind>& kinds, FaceKind kind) { return std::ranges::find(kinds, kind) != kinds.end(); }

bool waitFor(const std::function<bool()>& done, int ms) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    return done();
}

void wait(int ms) { waitFor([] { return false; }, ms); }

}  // namespace

TEST_CASE("Shelf poses follow CdShelf's spacing, tilt and dimming", "[cd]") {
    const float unit = 2;
    const CasePose centre = CasePose::shelf(0, unit);
    CHECK(centre.angle == 0);
    CHECK(centre.tx == 0);
    CHECK(centre.tz == 0);
    CHECK(centre.dim == 0);

    const CasePose next = CasePose::shelf(1, unit);
    CHECK(next.angle == Approx(62 * PI / 180));
    CHECK(next.tx == Approx(0.64 * CASE_W * unit));
    CHECK(next.tz == Approx(0.62 * CASE_W * unit));
    CHECK(next.dim == Approx(0.11));

    // Past the first neighbour cases bunch up 0.19 case-widths apart, no further tilt or depth.
    const CasePose far = CasePose::shelf(-3, unit);
    CHECK(far.angle == Approx(-62 * PI / 180));
    CHECK(far.tx == Approx(-(0.64 + 2 * 0.19) * CASE_W * unit));
    CHECK(far.tz == Approx(next.tz));
    CHECK(far.dim == Approx(0.33));
    CHECK(CasePose::shelf(9, unit).dim == Approx(0.7));  // capped

    const CasePose half = CasePose::shelf(0.5f, unit);
    CHECK(half.angle == Approx(31 * PI / 180));
}

TEST_CASE("The camera projects with its focal length and puts the floor under the case", "[cd]") {
    const ShelfCamera camera(QPointF(400, 300), 2);
    CHECK(camera.floorY() == Approx((CASE_H / 2 + 1.5) * 2));
    const Quad front = camera.quad(shutFaces().back(), CasePose::single(0));
    // The front sits half a case-depth nearer than the centre: scaled by focal / (focal − depth/2).
    const double focal = CASE_W * 2 * 3.1;
    const double k = focal / (focal - CASE_D / 2 * 2);
    CHECK(front[0].x() == Approx(400 - CASE_W / 2 * 2 * k));
    CHECK(front[0].y() == Approx(300 - CASE_H / 2 * 2 * k));
    CHECK(front[2].x() == Approx(400 + CASE_W / 2 * 2 * k));
    CHECK(front[2].y() == Approx(300 + CASE_H / 2 * 2 * k));

    const QRectF bounds = camera.bounds(CasePose::single(0));
    CHECK(bounds.center().x() == Approx(400));
    CHECK(bounds.center().y() == Approx(300));
    CHECK(bounds.width() == Approx(CASE_W * 2 * k));
    CHECK(ShelfCamera::forStage(1000, 3).centre() == QPointF(500, CASE_H * 3 * 0.56f));
}

TEST_CASE("Only faces turned toward the camera are drawn", "[cd]") {
    const ShelfCamera camera(QPointF(0, 0), 2);
    const auto facing = visible(camera, CasePose::single(0));
    CHECK(facing == std::vector<FaceKind>{FaceKind::Front});

    // Turned, the right edge comes toward you and its spine shows; the left one turns away.
    const auto turned = visible(camera, CasePose::single(30));
    CHECK(has(turned, FaceKind::Front));
    CHECK(has(turned, FaceKind::RightSpine));
    CHECK_FALSE(has(turned, FaceKind::LeftSpine));
    CHECK(has(visible(camera, CasePose::single(-30)), FaceKind::LeftSpine));

    // Open flat: the tray and the inside of the lid face you.
    const auto openFlat = visible(camera, CasePose::single(0, 1));
    CHECK(has(openFlat, FaceKind::TrayFront));
    CHECK(has(openFlat, FaceKind::LidInside));
    CHECK_FALSE(has(openFlat, FaceKind::Front));  // the lid's outside lies face down
}

TEST_CASE("A face's map puts its rectangle on the projected corners in true perspective", "[cd]") {
    const ShelfCamera camera(QPointF(500, 300), 2.5f);
    const CasePose pose = CasePose::shelf(0.7f, 2.5f);
    const Face& front = shutFaces().back();
    const Quad q = camera.quad(front, pose);
    const float w = front.w * 2.5f, h = front.h * 2.5f;
    const QTransform map = rectToQuad(w, h, q);
    const QPointF corners[] = {{0, 0}, {w, 0}, {w, h}, {0, h}};
    for (size_t i = 0; i < 4; ++i) {
        const QPointF p = map.map(corners[i]);
        CHECK(p.x() == Approx(q[i].x()).margin(1e-3));
        CHECK(p.y() == Approx(q[i].y()).margin(1e-3));
    }
    CHECK(map.type() == QTransform::TxProject);
    // The rectangle's middle lands where the 3D middle projects (not at the quad's average corner).
    const std::array<QVector3D, 4> middle{QVector3D(0, 0, 0), QVector3D(0, 0, 0), QVector3D(0, 0, 0), QVector3D(0, 0, 0)};
    const QPointF projected = camera.quad(middle, pose, false)[0];
    const QPointF mapped = map.map(QPointF(w / 2, h / 2));
    CHECK(mapped.x() == Approx(projected.x()).margin(1e-3));
    CHECK(mapped.y() == Approx(projected.y()).margin(1e-3));
    const double average = (q[0].x() + q[1].x() + q[2].x() + q[3].x()) / 4;
    CHECK(std::abs(average - projected.x()) > 1);
}

TEST_CASE("The lid swings about the hinge to lie flat to the left", "[cd]") {
    const float unit = 2;
    const ShelfCamera camera(QPointF(0, 0), unit);
    // Laid out open (fitOpen shifts the pair right by half a case), the whole thing spans about two case widths.
    const QRectF open = camera.bounds(CasePose::single(0, 1, CASE_W * unit / 2));
    CHECK(open.left() == Approx(-CASE_W * unit).margin(6 * unit));
    CHECK(open.right() == Approx(CASE_W * unit).margin(6 * unit));
    // Half open, the lid stands toward you, so it is drawn wider than its own half.
    const QRectF half = camera.bounds(CasePose::single(0, 0.5f));
    CHECK(half.height() > camera.bounds(CasePose::single(0)).height());
}

TEST_CASE("Hit tests use the visible faces; light shades faces turned from the upper left", "[cd]") {
    const ShelfCamera camera(QPointF(300, 200), 2);
    CHECK(camera.hits(QPointF(300, 200), CasePose::single(0)));
    CHECK_FALSE(camera.hits(QPointF(300 + CASE_W * 1.2, 200), CasePose::single(0)));
    CHECK(insideQuad(QPointF(1, 1), Quad{QPointF(0, 0), QPointF(2, 0), QPointF(2, 2), QPointF(0, 2)}));
    CHECK_FALSE(insideQuad(QPointF(3, 1), Quad{QPointF(0, 0), QPointF(2, 0), QPointF(2, 2), QPointF(0, 2)}));

    const Face& front = shutFaces().back();
    // Front faces the light almost square on: 0.55 + 0.45 × (0.62 / |L|) / 0.62, nearly 1.
    const float lambert = 0.62f / std::sqrt(0.45f * 0.45f + 0.65f * 0.65f + 0.62f * 0.62f);
    CHECK(camera.light(front, CasePose::single(0)) == Approx(0.55 + 0.45 * lambert / 0.62));
    CHECK(shadeFor(camera, front, CasePose::shelf(2, 2)) > shadeFor(camera, front, CasePose::single(0)));
    // The right spine faces away from a light on the left: the 0.55 floor.
    CHECK(camera.light(shutFaces()[1], CasePose::single(0)) == Approx(0.55));
}

TEST_CASE("Small helpers: glare, fit, spine label", "[cd]") {
    CHECK(glareCentre(0) == Approx(0.36));
    CHECK(glareCentre(62 * PI / 180) == Approx(0.06));
    CHECK(glareCentre(-PI) == Approx(0.66));  // clamped at a full shelf tilt
    CHECK(fitUnit(QSizeF(284, 125), false) == Approx(1));
    CHECK(fitUnit(QSizeF(284, 250), true) == Approx(1));
    CHECK(fitUnit(QSizeF(142, 500), false) == Approx(1));
    CHECK(spineLabel(Album{.id = "a", .name = "Kid A", .artist = "Radiohead"}) == QStringLiteral("RADIOHEAD  ·  KID A"));
    CHECK(spineLabel(Album{.id = "a", .name = "Untitled"}) == QStringLiteral("UNTITLED"));
}

TEST_CASE("The flight path starts as an open-layout box around the shelf slot and ends on the page", "[cd]") {
    const QRectF from(500, 400, 100, 90);
    const QRectF to(800, 50, 400, 180);
    CHECK(flight::startRect(from) == QRectF(400, 400, 200, 90));
    CHECK(flight::at(from, to, 0) == flight::startRect(from));
    CHECK(flight::at(from, to, 1) == to);
    const QRectF mid = flight::at(from, to, 0.5);
    CHECK(mid.left() == Approx(600));
    CHECK(mid.top() == Approx(225));
    CHECK(mid.right() == Approx(900));
    CHECK(mid.bottom() == Approx(360));
    CHECK(flight::LID_FROM == 0.6);
}

TEST_CASE("A disc turns once every 2.2 s at full speed and wraps its angle", "[cd]") {
    DiscSpin still;
    still.advance(1);
    CHECK(still.angle() == 0);
    CHECK(still.speed() == 0);

    DiscSpin playing(nullptr, true);
    CHECK(playing.speed() == 1);
    playing.advance(1.1);
    CHECK(playing.angle() == Approx(180));
    playing.advance(2.2 * 100);
    CHECK(playing.angle() == Approx(180));
    CHECK(playing.angle() < 36'000);

    // Pausing eases the speed down instead of stopping dead.
    playing.setPlaying(false);
    wait(120);
    CHECK(playing.speed() > 0);
    CHECK(playing.speed() < 1);
    REQUIRE(waitFor([&] { return playing.speed() == 0; }, 3000));
}

TEST_CASE("A case flies to the page opening its lid, hands the lid over, and flies back closing it", "[cd]") {
    Ui ui;
    QQuickItem overlay;
    overlay.setSize(QSizeF(1200, 800));
    CaseFlight flight(ui.context, &overlay);
    flight.setSize(overlay.size());
    JewelCase page(ui.context, &overlay);
    page.setFitOpen(true);
    page.setPosition(QPointF(700, 40));
    page.setSize(QSizeF(400, 176));
    int changes = 0;
    QObject::connect(&flight, &CaseFlight::changed, [&] { ++changes; });

    const Album album{.id = "al1", .name = "Kid A", .artist = "Radiohead"};
    flight.launch(album, QRectF(500, 500, 100, 88));
    CHECK(flight.active());
    CHECK(flight.hidesOnPage("al1"));
    CHECK_FALSE(flight.hidesOnPage("al2"));
    CHECK_FALSE(flight.hidesOnShelf("al1"));
    CHECK_FALSE(flight.flyingCase()->isVisible());  // nowhere to fly to yet

    flight.attachPage("al1", &page, nullptr);
    flight.setTarget("al2", page.sceneBox());  // another album's page: ignored
    CHECK_FALSE(flight.flyingCase()->isVisible());
    flight.setTarget("al1", page.sceneBox());
    CHECK(flight.flyingCase()->isVisible());
    CHECK(flight.flyingCase()->position() == QPointF(400, 500));

    // The lid waits until the case is 60 % of the way there.
    REQUIRE(waitFor([&] { return flight.progress() > 0.3; }, 2000));
    if (flight.progress() < flight::LID_FROM) CHECK(flight.lid() == 0);
    REQUIRE(waitFor([&] { return !flight.active(); }, 4000));
    CHECK(flight.landed());
    CHECK(flight.lid() == 1);
    CHECK(page.lidOpen() == 1);  // handed over
    CHECK_FALSE(flight.hidesOnPage("al1"));
    CHECK_FALSE(flight.flyingCase()->isVisible());

    flight.returnFrom("al1");
    CHECK(flight.active());
    CHECK(flight.hidesOnShelf("al1"));
    CHECK(flight.flyingCase()->isVisible());
    REQUIRE(waitFor([&] { return !flight.active(); }, 4000));
    CHECK(flight.progress() == 0);
    CHECK(flight.lid() == 0);
    CHECK(changes >= 4);
}

TEST_CASE("A flight without a page gives up, a cancelled one is gone, reduce motion skips it", "[cd]") {
    Ui ui;
    CaseFlight flight(ui.context);
    const Album album{.id = "al1", .name = "Kid A"};

    flight.launch(album, QRectF(0, 0, 100, 88));
    REQUIRE(waitFor([&] { return !flight.active(); }, flight::GIVE_UP_MS + 1000));
    CHECK(flight.landed());

    flight.launch(album, QRectF(0, 0, 100, 88));
    flight.cancel();
    CHECK_FALSE(flight.active());
    flight.returnFrom("al1");  // its destination was dropped: nothing to fly back from
    CHECK_FALSE(flight.active());

    ui.prefs.set(GlassStyle::Balanced, true);
    flight.launch(album, QRectF(0, 0, 100, 88));
    CHECK_FALSE(flight.active());
}

TEST_CASE("A jewel case lays out from its box and its stage hit-tests the topmost case", "[cd]") {
    Ui ui;
    JewelCase box(ui.context);
    box.setSize(QSizeF(284, 125));
    CHECK(box.camera().unit() == Approx(1));
    CHECK(box.pose().tx == 0);
    box.setFitOpen(true);
    CHECK(box.camera().unit() == Approx(1));
    CHECK(box.pose().tx == Approx(CASE_W / 2));  // the tray in the right half
    CHECK(box.hits(QPointF(213, 62)));
    CHECK_FALSE(box.hits(QPointF(71, 62)));  // shut: the left half is empty
    box.setLidOpen(1);
    CHECK(box.hits(QPointF(71, 62)));  // open: the lid lies there

    CaseStage stage(ui.context);
    stage.setCamera(ShelfCamera(QPointF(500, 150), 2));
    stage.setCases({{"far", "", "", CasePose::shelf(1, 2)}, {"near", "", "", CasePose::shelf(0, 2)}});
    CHECK(stage.caseAt(QPointF(500, 150)) == 1);
    CHECK(stage.caseAt(QPointF(500, 600)) == -1);
}
