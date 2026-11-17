// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QMouseEvent>
#include <QQuickItem>
#include <cmath>
#include <limits>
#include <vector>

#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/control_math.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo::ui;
using namespace apollo::ui::controls;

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

void mouse(QQuickItem* item, QEvent::Type type, double x, double y = 8) {
    const QPointF at(x, y);
    const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, at, at, at, Qt::LeftButton, held, Qt::NoModifier);
    QCoreApplication::sendEvent(item, &event);
}

}  // namespace

TEST_CASE("slider value follows the pointer and stays in range", "[controls]") {
    REQUIRE(sliderValueAt(50, 200) == Catch::Approx(0.25));
    REQUIRE(sliderValueAt(0, 200) == 0);
    REQUIRE(sliderValueAt(200, 200) == 1);
    REQUIRE(sliderValueAt(-30, 200) == 0);
    REQUIRE(sliderValueAt(400, 200) == 1);
    REQUIRE(sliderValueAt(10, 0) == 0);
}

TEST_CASE("a slider drag reports moves and commits once on release", "[controls]") {
    Ui ui;
    ThinSlider slider(ui.context, &ui.root);
    slider.setSize(QSizeF(200, 16));
    std::vector<double> moves;
    std::vector<double> commits;
    QObject::connect(&slider, &ThinSlider::moved, [&](double v) { moves.push_back(v); });
    QObject::connect(&slider, &ThinSlider::committed, [&](double v) { commits.push_back(v); });

    mouse(&slider, QEvent::MouseButtonPress, 20);
    mouse(&slider, QEvent::MouseMove, 100);
    mouse(&slider, QEvent::MouseMove, 260);
    REQUIRE(commits.empty());
    mouse(&slider, QEvent::MouseButtonRelease, 260);

    REQUIRE(moves.size() >= 3);
    REQUIRE(moves[0] == Catch::Approx(0.1));
    REQUIRE(moves[1] == Catch::Approx(0.5));
    REQUIRE(commits.size() == 1);
    REQUIRE(commits[0] == 1);
    REQUIRE(slider.value() == 1);

    slider.setValue(-2);
    REQUIRE(slider.value() == 0);
}

TEST_CASE("number box shows two decimals at most, without trailing zeros", "[controls]") {
    REQUIRE(formatNumber(1.5) == "1.5");
    REQUIRE(formatNumber(100) == "100");
    REQUIRE(formatNumber(0.25) == "0.25");
    REQUIRE(formatNumber(2.345678) == "2.35");
    REQUIRE(formatNumber(-3.1) == "-3.1");
    REQUIRE(formatNumber(-0.001) == "0");
}

TEST_CASE("number box accepts finite numbers with either decimal mark", "[controls]") {
    REQUIRE(parseNumber("1.5") == 1.5);
    REQUIRE(parseNumber("1,5") == 1.5);
    REQUIRE(parseNumber("-12") == -12);
    REQUIRE(parseNumber(" 3 ") == 3);
    REQUIRE(parseNumber("1.") == 1);
    REQUIRE_FALSE(parseNumber(""));
    REQUIRE_FALSE(parseNumber("-"));
    REQUIRE_FALSE(parseNumber("abc"));
    REQUIRE_FALSE(parseNumber("1.2.3"));
    REQUIRE_FALSE(parseNumber("1,000.5"));
    REQUIRE_FALSE(parseNumber("inf"));
    REQUIRE_FALSE(parseNumber("nan"));
    REQUIRE_FALSE(parseNumber("1e999"));
}

TEST_CASE("a switch flips and reports on click", "[controls]") {
    Ui ui;
    Switch toggle(ui.context, &ui.root);
    std::vector<bool> seen;
    QObject::connect(&toggle, &Switch::toggled, [&](bool on) { seen.push_back(on); });
    mouse(&toggle, QEvent::MouseButtonPress, 10);
    mouse(&toggle, QEvent::MouseButtonRelease, 10);
    REQUIRE(toggle.checked());
    mouse(&toggle, QEvent::MouseButtonPress, 10);
    mouse(&toggle, QEvent::MouseButtonRelease, 10);
    REQUIRE_FALSE(toggle.checked());
    REQUIRE(seen == std::vector<bool>{true, false});
}

TEST_CASE("segmented reports the clicked option", "[controls]") {
    Ui ui;
    Segmented choice(ui.context, {"Frosted", "Balanced", "Liquid"}, &ui.root);
    int picked = -1;
    QObject::connect(&choice, &Segmented::selected, [&](int i) { picked = i; });
    const auto segments = choice.childItems();
    // The frame comes first, then one item per option.
    REQUIRE(segments.size() == 4);
    QQuickItem* liquid = segments[3];
    mouse(liquid, QEvent::MouseButtonPress, 5, 5);
    mouse(liquid, QEvent::MouseButtonRelease, 5, 5);
    REQUIRE(picked == 2);
    REQUIRE(choice.implicitWidth() > liquid->x() + liquid->width());
}

TEST_CASE("text field and number box edit and report", "[controls]") {
    Ui ui;
    TextField field(ui.context, "Server", false, &ui.root);
    field.setText("https://music.example");
    REQUIRE(field.text() == "https://music.example");

    NumberBox box(ui.context, "dB", &ui.root);
    box.setValue(-3.456);
    // The text input is the box's own child; read it back through the item tree.
    bool shown = false;
    for (QQuickItem* child : box.childItems()) {
        if (child->property("text").toString() == "-3.46") shown = true;
    }
    REQUIRE(shown);
}
