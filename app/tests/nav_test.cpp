// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <cmath>

#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/shell/liquid_selector.hpp"
#include "apollo/ui/shell/nav.hpp"
#include "apollo/ui/shell/nav_items.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo::ui;
using Catch::Approx;

namespace {
void pump(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
}

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

struct Ui {
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem pages;
    QQuickItem chrome;
    Backdrop backdrop{&pages, &chrome};
    UiContext context{prefs, covers, backdrop, backdrop};
};

LiquidSelector* selectorOf(QQuickItem& nav) { return nav.findChild<LiquidSelector*>(); }

void click(QQuickItem* item) {
    const QPointF at(item->width() / 2, item->height() / 2);
    QMouseEvent press(QEvent::MouseButtonPress, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(item, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, at, at, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(item, &release);
}
}  // namespace

TEST_CASE("the drop's leading edge is the one on the side it travels toward", "[nav]") {
    const Span home{0, 40};
    const Span far{200, 260};
    // Moving right: the end leads, the start trails.
    REQUIRE(dropSpan(home, far, 0.5, 0.25) == Span{50, 150});
    // Moving left: the start leads.
    REQUIRE(dropSpan(far, home, 0.5, 0.25) == Span{100, 205});
    REQUIRE(dropSpan(home, far, 1, 1) == far);
    REQUIRE(dropSpan(home, far, 0, 0) == home);
}

TEST_CASE("the drop takes its cross position from the target and never turns inside out", "[nav]") {
    const QRectF tab(100, 6, 80, 40);
    DropShape rest = dropShape(tab, 100, 180, false, false);
    REQUIRE(rest.box == tab);
    REQUIRE(rest.radius == Approx(20));
    // Edges crossed by an overshoot: ordered, and at least half the option long.
    DropShape crossed = dropShape(tab, 150, 140, false, false);
    REQUIRE(crossed.box.left() == Approx(140));
    REQUIRE(crossed.box.width() == Approx(40));
}

TEST_CASE("liquid runs thinner as it stretches, down to sqrt(0.62)", "[nav]") {
    const QRectF tab(0, 6, 100, 40);
    REQUIRE(dropShape(tab, 0, 100, false, true).box.height() == Approx(40));
    const DropShape stretched = dropShape(tab, 0, 125, false, true);
    REQUIRE(stretched.box.height() == Approx(40 * std::sqrt(0.8)));
    REQUIRE(stretched.box.center().y() == Approx(26));
    REQUIRE(dropShape(tab, 0, 1000, false, true).box.height() == Approx(40 * std::sqrt(0.62)));
    // Balanced and Frosted keep their thickness.
    REQUIRE(dropShape(tab, 0, 1000, false, false).box.height() == Approx(40));
}

TEST_CASE("a vertical drop has 0.3 of its width (at most 44) as its corner", "[nav]") {
    const DropShape d = dropShape(QRectF(8, 60, 44, 44), 60, 104, true, false);
    REQUIRE(d.box == QRectF(8, 60, 44, 44));
    REQUIRE(d.radius == Approx(13.2));
}

TEST_CASE("the top nav is 52 tall and loses its labels when compact", "[nav]") {
    Ui ui;
    TopNav nav(ui.context);
    REQUIRE(nav.height() == 52);
    const double wide = nav.width();
    nav.setLabels(false);
    // 6 + mark 44 + 8 tabs of (2 + 46) + 6.
    REQUIRE(nav.width() == Approx(440));
    REQUIRE(wide > nav.width() + 100);
}

TEST_CASE("the top nav's drop sits on the selected tab", "[nav]") {
    Ui ui;
    ui.prefs.set(GlassStyle::Balanced, true);
    TopNav nav(ui.context);
    nav.setLabels(false);
    LiquidSelector* selector = selectorOf(nav);
    REQUIRE(selector);
    REQUIRE(selector->target() == QRectF(52, 6, 46, 40));
    nav.setSelected(Dest::Kind::Settings);
    REQUIRE(selector->target() == QRectF(6 + 44 + 7 * 48 + 2, 6, 46, 40));
    REQUIRE(selector->edges() == Span{388, 434});
    // Not a top-level destination: no drop.
    nav.setSelected(Dest::Kind::Album);
    REQUIRE_FALSE(selector->target());
}

TEST_CASE("the rail is a 60 wide capsule hugging its buttons", "[nav]") {
    Ui ui;
    Rail rail(ui.context);
    REQUIRE(rail.width() == 60);
    // 8 + 8 buttons of 44 + 7 gaps of 4 + divider (4 + 1 + 4 + 4) + 8.
    REQUIRE(rail.height() == Approx(409));
    LiquidSelector* selector = selectorOf(rail);
    REQUIRE(selector->target() == QRectF(8, 8, 44, 44));
    rail.setSelected(Dest::Kind::Settings);
    REQUIRE(selector->target() == QRectF(8, 409 - 8 - 44, 44, 44));
}

TEST_CASE("clicking a tab or a rail button asks for its destination", "[nav]") {
    Ui ui;
    TopNav nav(ui.context);
    Rail rail(ui.context);
    std::vector<Dest::Kind> asked;
    QObject::connect(&nav, &TopNav::selected, [&](Dest::Kind k) { asked.push_back(k); });
    QObject::connect(&rail, &Rail::selected, [&](Dest::Kind k) { asked.push_back(k); });
    click(nav.findChildren<NavTab*>().at(3));
    click(rail.findChildren<RailButton*>().at(7));
    REQUIRE(asked == std::vector{Dest::Kind::Songs, Dest::Kind::Settings});
}

TEST_CASE("balanced: the leading edge runs ahead, then the drop gathers on the target", "[nav]") {
    GlassPrefs prefs;
    prefs.set(GlassStyle::Balanced, false);
    QQuickItem parent;
    LiquidSelector selector(prefs, false, Qt::white, &parent);
    selector.setTarget(QRectF(0, 0, 40, 40));
    REQUIRE(selector.edges() == Span{0, 40});
    selector.setTarget(QRectF(300, 0, 40, 40));
    pump(60);
    const Span mid = *selector.edges();
    REQUIRE(mid.end - mid.start > 40);
    pump(1500);
    REQUIRE(selector.edges()->start == Approx(300));
    REQUIRE(selector.edges()->end == Approx(340));
}

TEST_CASE("frosted: the pill glides whole", "[nav]") {
    GlassPrefs prefs;
    prefs.set(GlassStyle::Frosted, false);
    QQuickItem parent;
    LiquidSelector selector(prefs, true, Qt::white, &parent);
    selector.setTarget(QRectF(8, 8, 44, 44));
    selector.setTarget(QRectF(8, 300, 44, 44));
    pump(60);
    const Span mid = *selector.edges();
    REQUIRE(mid.start > 8);
    REQUIRE(mid.end - mid.start == Approx(44).margin(0.01));
}
