// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_session.hpp>

#include <QCoreApplication>
#include <clocale>

// Qt needs an application object before networking, timers or D-Bus work; Catch2 then runs on the main thread.
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // QCoreApplication sets the C locale from the environment; libmpv refuses to start unless numbers use '.'.
    std::setlocale(LC_NUMERIC, "C");
    return Catch::Session().run(argc, argv);
}
