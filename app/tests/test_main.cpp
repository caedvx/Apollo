// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_session.hpp>

#include <QGuiApplication>
#include <clocale>

#include "apollo/ui/theme/theme.hpp"

// Items need a QGuiApplication; tests run on the offscreen platform (no window manager, software renderer).
int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    apollo::ui::type::loadFonts();
    return Catch::Session().run(argc, argv);
}
