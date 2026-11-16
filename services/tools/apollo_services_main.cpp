// SPDX-License-Identifier: AGPL-3.0-or-later
#include <QCoreApplication>
#include <clocale>
#include <cstdio>
#include <string>

#include "apollo/services/config/importer.hpp"
#include "apollo/services/config/keyring.hpp"
#include "apollo/services/config/paths.hpp"
#include "apollo/services/runtime/app_services.hpp"

using namespace apollo::services;

namespace {

int usage() {
    std::puts("usage: apollo-services --import | --ping");
    std::puts("  --import  copy settings, EQ, taste and caches from the old app (backs up what it replaces)");
    std::puts("  --ping    log in with the saved password and report the result");
    return 2;
}

int ping() {
    AppServices app;
    int result = 1;
    QObject::connect(&app, &AppServices::connected, [&] {
        std::printf("Connected to %s as %s\n", app.config().serverUrl.c_str(), app.config().user.c_str());
        result = 0;
        QCoreApplication::quit();
    });
    QObject::connect(&app, &AppServices::loginFailed, [](const QString& message) {
        std::fprintf(stderr, "%s\n", message.toUtf8().constData());
        QCoreApplication::quit();
    });
    QObject::connect(&app, &AppServices::loginNeeded, [] {
        std::fputs("No saved password; log in from the app first\n", stderr);
        QCoreApplication::quit();
    });
    app.connectSaved();
    QCoreApplication::exec();
    return result;
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication qt(argc, argv);
    // libmpv refuses to start unless numbers use '.'.
    std::setlocale(LC_NUMERIC, "C");
    if (argc != 2) return usage();
    std::string command = argv[1];
    if (command == "--import") {
        std::puts(importLegacy(legacyDirs(), currentDirs()).c_str());
        return 0;
    }
    if (command == "--ping") return ping();
    return usage();
}
