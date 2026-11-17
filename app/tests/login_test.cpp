// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStringList>
#include <vector>

#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/login/login_screen.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo::ui;

namespace {
class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

// The screen with a real UiContext; fields and button are found by object name, like the old app's testTag.
struct Rig {
    QQuickWindow window;
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem* pages = new QQuickItem(window.contentItem());
    QQuickItem* chrome = new QQuickItem(window.contentItem());
    Backdrop backdrop{pages, chrome};
    UiContext ui{prefs, covers, backdrop, backdrop};
    LoginScreen* screen = new LoginScreen(ui, QStringLiteral("  https://music.example  "), QStringLiteral(" roy "), chrome);
    std::vector<QStringList> spy;
    QMetaObject::Connection listen = QObject::connect(screen, &LoginScreen::submitted, screen,
        [this](const QString& url, const QString& user, const QString& password) { spy.push_back({url, user, password}); });

    TextField* field(const char* name) { return screen->findChild<TextField*>(QString::fromLatin1(name)); }
    PillButton* button() { return screen->findChild<PillButton*>(QStringLiteral("signIn")); }
};
}  // namespace

TEST_CASE("sign in emits the trimmed server and user with the password as typed", "[login]") {
    Rig r;
    emit r.field("password")->edited(QStringLiteral(" secret "));
    emit r.button()->clicked();
    REQUIRE(r.spy.size() == 1);
    REQUIRE(r.spy[0][0] == QStringLiteral("https://music.example"));
    REQUIRE(r.spy[0][1] == QStringLiteral("roy"));
    REQUIRE(r.spy[0][2] == QStringLiteral(" secret "));
}

TEST_CASE("edited fields are what gets submitted, Enter in any field submits", "[login]") {
    Rig r;
    emit r.field("server")->edited(QStringLiteral("http://nas:4533"));
    emit r.field("user")->edited(QStringLiteral("guest"));
    emit r.field("password")->edited(QStringLiteral("pw"));
    emit r.field("server")->submitted();
    REQUIRE(r.spy.size() == 1);
    REQUIRE(r.spy[0][0] == QStringLiteral("http://nas:4533"));
    REQUIRE(r.spy[0][1] == QStringLiteral("guest"));
    REQUIRE(r.spy[0][2] == QStringLiteral("pw"));
}

TEST_CASE("no password, no submit; the button is disabled", "[login]") {
    Rig r;
    REQUIRE_FALSE(r.button()->isEnabled());
    emit r.field("password")->submitted();
    emit r.button()->clicked();
    REQUIRE(r.spy.empty());
    emit r.field("password")->edited(QStringLiteral("pw"));
    REQUIRE(r.button()->isEnabled());
    emit r.field("password")->edited(QString());
    REQUIRE_FALSE(r.button()->isEnabled());
}

TEST_CASE("busy blocks a second submit until it clears", "[login]") {
    Rig r;
    emit r.field("password")->edited(QStringLiteral("pw"));
    emit r.field("password")->submitted();
    r.screen->setBusy(true);
    REQUIRE_FALSE(r.button()->isEnabled());
    emit r.field("password")->submitted();
    emit r.button()->clicked();
    REQUIRE(r.spy.size() == 1);
    r.screen->setError(QStringLiteral("Wrong username or password"));
    r.screen->setBusy(false);
    REQUIRE(r.button()->isEnabled());
    emit r.button()->clicked();
    REQUIRE(r.spy.size() == 2);
}

TEST_CASE("the screen fills its parent and centres a 360 column", "[login]") {
    Rig r;
    r.chrome->setSize(QSizeF(1000, 700));
    REQUIRE(r.screen->size() == QSizeF(1000, 700));
    QQuickItem* password = r.field("password");
    REQUIRE(password->width() == 360);
    REQUIRE(password->x() == 320);
}
