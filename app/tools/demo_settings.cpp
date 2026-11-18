// SPDX-License-Identifier: AGPL-3.0-or-later
// Settings page check. Usage: apollo-demo-settings [--capture out.png] [--offset PX] [--width PX]
// Two pages side by side over a dim ground: on the left exclusive output with two interfaces and nothing connected;
// on the right shared output with PipeWire warnings, MusicBrainz and ListenBrainz connected, a sync running and an
// import result. --offset scrolls both pages down that far; --width sets the window width (default 1600).
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>
#include <cmath>

#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/settings/settings_page.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo::ui;

namespace {

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

/// Keeps edits so the page can be clicked through in the window.
class DemoSettings : public SettingsSource {
public:
    SettingsState s;
    BrainzSettings b;
    ImportState i;

    SettingsState state() const override { return s; }
    void change(const SettingsState& next) override {
        s = next;
        emit changed();
    }
    void refreshOutput() override {}
    void signOut() override {}
    BrainzSettings brainz() const override { return b; }
    void connectMusicBrainz(const QString& user, const QString&) override {
        b.musicBrainzUser = user;
        emit changed();
    }
    void disconnectMusicBrainz() override {
        b.musicBrainzUser.reset();
        emit changed();
    }
    void setMusicBrainzOn(bool on) override {
        b.musicBrainzOn = on;
        emit changed();
    }
    void connectListenBrainz(const QString&) override {
        b.listenBrainzConnected = true;
        emit changed();
    }
    void disconnectListenBrainz() override {
        b.listenBrainzConnected = false;
        emit changed();
    }
    void setListenBrainzOn(bool on) override {
        b.listenBrainzOn = on;
        emit changed();
    }
    void syncAll() override {}
    ImportState importState() const override { return i; }
    void importFromLegacy() override {}
};

void fill(DemoSettings& left, DemoSettings& right) {
    for (DemoSettings* d : {&left, &right}) {
        d->s.serverUrl = QStringLiteral("https://music.example.net");
        d->s.user = QStringLiteral("Yuru");
        d->s.devices = {{QStringLiteral("hw:CARD=USB,DEV=0"), QStringLiteral("USB Audio DAC")},
                        {QStringLiteral("hw:CARD=PCH,DEV=0"), QStringLiteral("HDA Intel PCH")}};
        d->s.device = QStringLiteral("hw:CARD=USB,DEV=0");
    }
    right.s.exclusive = false;
    right.s.warnings = {QStringLiteral("System volume is at 80%, so samples are scaled."),
                        QStringLiteral("PipeWire allows only 48000 Hz, so other rates are resampled.")};
    right.s.glass = GlassStyle::Liquid;
    right.s.shell = ShellLayout::Islands;
    right.s.reduceMotion = true;
    right.b = BrainzSettings{.musicBrainzUser = QStringLiteral("yuru"),
                             .listenBrainzConnected = true,
                             .status = QStringLiteral("Syncing… Albums: 12"),
                             .busy = true};
    right.i = ImportState{.status = QStringLiteral("Imported config.json, eq (2 files), taste.json")};
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    QString capture;
    double offset = 0;
    int width = 1600;
    const QStringList args = app.arguments();
    for (qsizetype i = 1; i + 1 < args.size(); ++i) {
        if (args[i] == "--capture") capture = args[i + 1];
        if (args[i] == "--offset") offset = args[i + 1].toDouble();
        if (args[i] == "--width") width = args[i + 1].toInt();
    }

    GlassPrefs prefs;
    NoCovers covers;
    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(width, 1000);
    QQuickItem* root = window.contentItem();
    auto* art = new QQuickItem(root);
    auto* host = new QQuickItem(root);
    Backdrop backdrop(art, host);
    UiContext ui{prefs, covers, backdrop, backdrop};

    DemoSettings left;
    DemoSettings right;
    fill(left, right);
    auto* leftPage = new SettingsPage(ui, left, host);
    auto* rightPage = new SettingsPage(ui, right, host);
    auto* rule = new RoundedRect(host);
    rule->setColor(colors::Outline);

    auto place = [&] {
        const double half = std::round(window.width() / 2.0);
        host->setSize(QSizeF(window.width(), window.height()));
        art->setSize(host->size());
        leftPage->setSize(QSizeF(half, window.height()));
        rightPage->setPosition(QPointF(half, 0));
        rightPage->setSize(QSizeF(window.width() - half, window.height()));
        rule->setPosition(QPointF(half, 0));
        rule->setSize(QSizeF(1, window.height()));
        leftPage->setChrome(0, 96);
        rightPage->setChrome(0, 96);
        leftPage->scroll()->scrollTo(offset);
        rightPage->scroll()->scrollTo(offset);
    };
    QObject::connect(&window, &QWindow::widthChanged, &window, place);
    QObject::connect(&window, &QWindow::heightChanged, &window, place);
    place();

    window.show();
    if (!capture.isEmpty()) {
        QTimer::singleShot(1000, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
