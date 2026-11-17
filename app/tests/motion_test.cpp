// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <vector>

#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo::ui;

namespace {
void pump(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
}
}  // namespace

TEST_CASE("expo-out is the house curve", "[motion]") {
    QEasingCurve c = motion::expoOut();
    REQUIRE(c.valueForProgress(0) == Catch::Approx(0));
    REQUIRE(c.valueForProgress(1) == Catch::Approx(1));
    // Expo-out covers most of the way early.
    REQUIRE(c.valueForProgress(0.25) > 0.6);
}

TEST_CASE("a tween reaches its target and retargets from where it is", "[motion]") {
    double seen = 0;
    QObject owner;
    Tween t(0, [&](double v) { seen = v; }, &owner);
    t.to(100, 100);
    pump(60);
    REQUIRE(seen > 0);
    REQUIRE(seen < 100);
    const double mid = seen;
    t.to(0, 100);
    pump(20);
    REQUIRE(seen <= mid + 1);
    pump(200);
    REQUIRE(seen == Catch::Approx(0));
}

TEST_CASE("a critically damped spring settles without overshoot", "[motion]") {
    double peak = 0;
    double last = 0;
    QObject owner;
    Spring s(0, springs::SETTLE, [&](double v) { last = v; peak = std::max(peak, v); }, &owner);
    s.to(1);
    pump(800);
    REQUIRE(last == Catch::Approx(1));
    REQUIRE(peak <= 1.0001);
}

TEST_CASE("an underdamped spring overshoots, then settles", "[motion]") {
    double peak = 0;
    double last = 0;
    QObject owner;
    Spring s(0, springs::selection(true), [&](double v) { last = v; peak = std::max(peak, v); }, &owner);
    s.to(1);
    pump(1500);
    REQUIRE(peak > 1.0);
    REQUIRE(last == Catch::Approx(1));
}

TEST_CASE("retargeting a finished tween never jumps to the new target", "[motion]") {
    std::vector<double> seen;
    QObject owner;
    Tween t(0, [&](double v) { seen.push_back(v); }, &owner);
    t.to(1, 30);
    pump(120);
    REQUIRE(t.value() == Catch::Approx(1));
    seen.clear();
    t.to(5, 200);
    REQUIRE((seen.empty() || seen.front() < 2));
}
