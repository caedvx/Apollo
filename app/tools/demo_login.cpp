// SPDX-License-Identifier: AGPL-3.0-or-later
// Login screen check. Usage: apollo-demo-login [--capture out.png] [--state all|normal|error|busy]
// "all" shows the three states side by side. While the controls are stubs (they draw nothing and have no size),
// plain stand-ins are drawn into them here so the layout can be judged; real controls get none.
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>
#include <cmath>
#include <vector>

#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/login/login_screen.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo::ui;

namespace {
class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

void standInField(TextField* field, const QString& placeholder, const QString& value) {
    if (!field->childItems().isEmpty()) return;
    field->setImplicitHeight(40);
    auto* box = new RoundedRect(field);
    box->setColor(colors::Glass);
    box->setBorder(colors::Outline, 1);
    box->setRadius(10);
    box->setSize(QSizeF(360, 40));
    auto* text = new Text(value.isEmpty() ? placeholder : value, type::body(), value.isEmpty() ? colors::OnBgMuted : colors::OnBg, field);
    text->setPosition(QPointF(12, (40 - text->implicitHeight()) / 2));
}

void standInButton(PillButton* button, const QString& label, bool enabled) {
    if (!button->childItems().isEmpty()) return;
    const double h = 9 + 9 + std::ceil(QFontMetricsF(type::body()).height());
    button->setImplicitHeight(h);
    auto* pill = new RoundedRect(button);
    pill->setColor(enabled ? colors::OnBg : colors::white(0.12));
    pill->setRadius(h / 2);
    pill->setSize(QSizeF(360, h));
    QFont font = type::body();
    font.setWeight(QFont::DemiBold);
    auto* text = new Text(label, font, enabled ? colors::Bg : colors::white(0.38), button);
    text->setPosition(QPointF((360 - text->implicitWidth()) / 2, 9));
}

LoginScreen* makeScreen(UiContext& ui, QQuickItem* host, const QString& state) {
    const QString url = QStringLiteral("https://music.example.net");
    const QString user = QStringLiteral("roy");
    auto* screen = new LoginScreen(ui, url, user, host);
    const bool typed = state != QStringLiteral("normal");
    if (typed) emit screen->findChild<TextField*>(QStringLiteral("password"))->edited(QStringLiteral("hunter2"));
    if (state == QStringLiteral("error")) screen->setError(QStringLiteral("Wrong username or password"));
    if (state == QStringLiteral("busy")) screen->setBusy(true);
    standInField(screen->findChild<TextField*>(QStringLiteral("server")), QStringLiteral("Server"), url);
    standInField(screen->findChild<TextField*>(QStringLiteral("user")), QStringLiteral("Username"), user);
    standInField(screen->findChild<TextField*>(QStringLiteral("password")), QStringLiteral("Password"), typed ? QStringLiteral("•••••••") : QString());
    standInButton(screen->findChild<PillButton*>(QStringLiteral("signIn")),
                  state == QStringLiteral("busy") ? QStringLiteral("Connecting…") : QStringLiteral("Sign in"), state == QStringLiteral("error"));
    return screen;
}
}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    QString capture;
    QString state = QStringLiteral("all");
    const QStringList args = app.arguments();
    for (qsizetype i = 1; i + 1 < args.size(); ++i) {
        if (args[i] == "--capture") capture = args[i + 1];
        if (args[i] == "--state") state = args[i + 1];
    }

    GlassPrefs prefs;
    NoCovers covers;
    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);
    QQuickItem* root = window.contentItem();
    auto* pages = new QQuickItem(root);
    pages->setSize(QSizeF(1280, 820));
    auto* chrome = new QQuickItem(root);
    chrome->setSize(QSizeF(1280, 820));
    Backdrop backdrop(pages, chrome);
    UiContext ui{prefs, covers, backdrop, backdrop};

    const QStringList states = state == QStringLiteral("all") ? QStringList{"normal", "error", "busy"} : QStringList{state};
    // The compositor may tile the window to another size: the hosts follow it, and each screen fills its host.
    std::vector<QQuickItem*> hosts;
    std::vector<QQuickItem*> rules;
    for (qsizetype i = 0; i < states.size(); ++i) {
        auto* host = new QQuickItem(chrome);
        host->setClip(true);
        hosts.push_back(host);
        makeScreen(ui, host, states[i]);
        if (i > 0) {
            auto* rule = new RoundedRect(chrome);
            rule->setColor(colors::Outline);
            rules.push_back(rule);
        }
    }
    auto place = [&] {
        const double w = window.width() / static_cast<double>(hosts.size());
        chrome->setSize(QSizeF(window.width(), window.height()));
        pages->setSize(chrome->size());
        for (std::size_t i = 0; i < hosts.size(); ++i) {
            hosts[i]->setPosition(QPointF(std::round(w * static_cast<double>(i)), 0));
            hosts[i]->setSize(QSizeF(std::round(w), window.height()));
            if (i > 0) {
                rules[i - 1]->setPosition(QPointF(std::round(w * static_cast<double>(i)), 0));
                rules[i - 1]->setSize(QSizeF(1, window.height()));
            }
        }
    };
    QObject::connect(&window, &QWindow::widthChanged, &window, place);
    QObject::connect(&window, &QWindow::heightChanged, &window, place);
    place();

    window.show();
    if (!capture.isEmpty()) {
        QTimer::singleShot(800, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
