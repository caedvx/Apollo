// SPDX-License-Identifier: AGPL-3.0-or-later
// The Apollo desktop app: logs in with the saved password (or shows the login screen), then the shell.
// Usage: apollo [--dev] [--capture FILE] | apollo --import
//   --dev      window titled "Apollo dev" (scripts/gpu-capture.sh sends it to the headless output)
//   --capture  grab the window 1.5 s after it shows, save it to FILE and quit
//   --import   copy settings, EQ, taste and caches from the old app, then quit
// APOLLO_DEBUG_DIR starts the scripted debug driver; APOLLO_SLOWMO stretches every animation; APOLLO_JANK logs
// stuttering frames.
#include <QGuiApplication>
#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>
#include <cstdio>
#include <memory>

#include "apollo/services/config/importer.hpp"
#include "apollo/services/config/paths.hpp"
#include "apollo/services/runtime/app_services.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/debug/debug_driver.hpp"
#include "apollo/ui/desktop/app_identity.hpp"
#include "apollo/ui/desktop/jank_log.hpp"
#include "apollo/ui/desktop/window_size.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/login/login_screen.hpp"
#include "apollo/ui/lyrics/lyrics_feed.hpp"
#include "apollo/ui/player/now_playing.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/settings/services_settings.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/page_registry.hpp"
#include "apollo/ui/shell/session_cover_loader.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

/// The login screen on black. Its glass fields look through the ground, which is all there is behind them.
class LoginStage {
public:
    LoginStage(QQuickItem* root, GlassPrefs& glass, CoverLoader& covers, const services::Config& config)
        : ground_(new RoundedRect(root)),
          backdrop_(ground_, root),
          ui_{glass, covers, backdrop_, backdrop_},
          screen_(new LoginScreen(ui_, QString::fromStdString(config.serverUrl), QString::fromStdString(config.user), root)) {
        ground_->setColor(colors::Bg);
        auto fill = [root, this] {
            ground_->setSize(root->size());
            screen_->setSize(root->size());
        };
        QObject::connect(root, &QQuickItem::widthChanged, screen_, fill);
        QObject::connect(root, &QQuickItem::heightChanged, screen_, fill);
        fill();
    }
    ~LoginStage() {
        delete screen_;
        delete ground_;
    }
    LoginStage(const LoginStage&) = delete;
    LoginStage& operator=(const LoginStage&) = delete;

    LoginScreen& screen() { return *screen_; }

private:
    RoundedRect* ground_;
    Backdrop backdrop_;
    UiContext ui_;
    LoginScreen* screen_;
};

bool qtMatchesBuild() {
    if (qstrcmp(qVersion(), QT_VERSION_STR) == 0) return true;
    std::fprintf(stderr, "Apollo was built against Qt %s but Qt %s is installed; rebuild Apollo after a Qt update.\n",
                 QT_VERSION_STR, qVersion());
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    // libmpv refuses to start unless numbers use '.'.
    std::setlocale(LC_NUMERIC, "C");
    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--import"))) {
        std::puts(services::importLegacy(services::legacyDirs(), services::currentDirs()).c_str());
        return 0;
    }
    // The glass backdrop uses Qt's private ShaderEffectSource, whose layout may change between Qt releases.
    if (!qtMatchesBuild()) return 1;
    type::loadFonts();
    applyAppIdentity();

    QString capture;
    if (qsizetype at = args.indexOf(QStringLiteral("--capture")); at >= 0 && at + 1 < args.size()) capture = args[at + 1];
    const bool dev = args.contains(QStringLiteral("--dev"));

    services::AppServices services;
    const services::Config config = services.config();
    GlassPrefs glass;
    glass.set(GlassPrefs::parse(config.glassStyle), config.reduceMotion);
    // Declared after `services`, so its workers stop before the session they fetch through goes away.
    SessionCoverLoader covers;

    QQuickWindow window;
    window.setTitle(dev ? QStringLiteral("Apollo dev") : QStringLiteral("Apollo"));
    window.setColor(colors::Bg);
    window.resize(1280, 820);
    QQuickItem* root = window.contentItem();
    WindowFill fill(window);

    // While the saved password is tried the login screen shows, busy, as in the old app.
    auto login = std::make_unique<LoginStage>(root, glass, covers, config);
    login->screen().setBusy(true);
    // Torn down in reverse: pages (in the shell) use the env, the env the library, the library its workers.
    std::unique_ptr<services::Executor> libraryWork;
    std::unique_ptr<LibraryData> library;
    std::unique_ptr<PageEnv> env;
    // Lyrics load on their own workers, which stop before the session's lyrics service goes away.
    std::unique_ptr<lyrics::LyricsFeed> lyricsFeed;
    std::unique_ptr<AppShell> shell;
    auto dropShell = [&] {
        shell.reset();
        lyricsFeed.reset();
        env.reset();
        library.reset();
        libraryWork.reset();
    };

    auto wireLogin = [&] {
        QObject::connect(&login->screen(), &LoginScreen::submitted, &services,
                         [&](const QString& url, const QString& user, const QString& password) {
                             login->screen().setBusy(true);
                             services.login(url.toStdString(), user.toStdString(), password.toStdString());
                         });
    };
    wireLogin();

    QObject::connect(&services, &services::AppServices::loginNeeded, &window, [&] {
        if (login) login->screen().setBusy(false);
    });
    QObject::connect(&services, &services::AppServices::loginFailed, &window, [&](const QString& message) {
        if (!login) return;
        login->screen().setError(message);
        login->screen().setBusy(false);
    });
    QObject::connect(&services, &services::AppServices::connected, &window, [&] {
        services::Session& session = *services.session();
        services::SubsonicClient& api = *session.api;
        covers.attach(api, session.art.get(), services.dirs().cache / "server-covers");
        login.reset();
        dropShell();
        // The library loads on its own workers: session.work also runs the slow MusicBrainz artist refresh.
        libraryWork = std::make_unique<services::Executor>(2);
        library = std::make_unique<LibraryData>(api, *libraryWork);
        library->setAliases(session.artists->aliases());
        session.artists->setOnChanged([target = QPointer<LibraryData>(library.get())](const ArtistAliases& aliases) {
            QMetaObject::invokeMethod(
                qApp, [target, aliases] { if (target) target->setAliases(aliases); }, Qt::QueuedConnection);
        });
        const services::Config now = services.config();
        shell = std::make_unique<AppShell>(glass, covers, *session.player, parseShellLayout(now.shell), root);
        AppShell* s = shell.get();
        s->setNowPlayingLayout(parseNowPlayingLayout(now.nowPlaying));
        s->setWindowFilled(fill.filled());
        QObject::connect(&fill, &WindowFill::filledChanged, s, &AppShell::setWindowFilled);
        lyricsFeed = std::make_unique<lyrics::LyricsFeed>(std::make_unique<lyrics::ServiceLyrics>(*session.lyrics));
        s->setLyricsFeed(lyricsFeed.get());
        env = std::make_unique<PageEnv>(PageEnv{
            .ui = s->ui(),
            .player = *session.player,
            .api = api,
            .library = *library,
            .open = [s](const Dest& dest) { s->open(dest); },
            .back = [s] { s->back(); },
            .notice = [s](const QString& text) { s->showNotice(text); },
            .shell = s,
            .eq = session.eq.get(),
            .flight = s->flight(),
        });
        // Settings finds its source as a child of the shell (SettingsSource::find), so it goes with the shell.
        new ServicesSettings(services, shell.get());
        shell->setPageFactory(makePages(*env));
        QObject::connect(library.get(), &LibraryData::notice, shell.get(), &AppShell::showNotice);
        QObject::connect(session.eq.get(), &services::EqController::notice, shell.get(), &AppShell::showNotice);
        // Heart and stars from the player bar act on the playing song through the library, so every row agrees.
        LibraryData* lib = library.get();
        shell->setLibrary(lib);
        lib->setExternalSync([&services] {
            services::Session* now = services.session();
            return now ? now->brainz : nullptr;
        });
        services::PlayerController& player = *session.player;
        QObject::connect(shell.get(), &AppShell::starToggled, lib, [lib, &player](bool starred) {
            const services::PlayerState state = player.state();
            if (const Song* song = state.current()) lib->setStarred(StarTargets{.songIds = {song->id}}, starred);
        });
        QObject::connect(shell.get(), &AppShell::rated, lib, [lib, &player](int stars) {
            const services::PlayerState state = player.state();
            if (const Song* song = state.current()) lib->rateSong(song->id, stars);
        });
    });

    // Settings: sign out, and changes that show at once (glass, reduce motion, navigation shell).
    QObject::connect(&services, &services::AppServices::aboutToEndSession, &window, [&] {
        dropShell();
        covers.detach();
    });
    QObject::connect(&services, &services::AppServices::signedOut, &window, [&] {
        login = std::make_unique<LoginStage>(root, glass, covers, services.config());
        wireLogin();
    });
    QObject::connect(&services, &services::AppServices::configChanged, &window, [&] {
        const services::Config now = services.config();
        glass.set(GlassPrefs::parse(now.glassStyle), now.reduceMotion);
        if (!shell) return;
        shell->setShellLayout(parseShellLayout(now.shell));
        shell->setNowPlayingLayout(parseNowPlayingLayout(now.nowPlaying));
    });
    // A first-launch import can change the server and user the login screen offers; the saved login follows it.
    QObject::connect(&services, &services::AppServices::imported, &window, [&] {
        if (!login || services.session()) return;
        login = std::make_unique<LoginStage>(root, glass, covers, services.config());
        wireLogin();
        login->screen().setBusy(true);
    });

    DebugDriver::fromEnvironment(window, &app);
    JankLog::fromEnvironment(window);
    window.show();
    services.importOnFirstLaunch();
    services.connectSaved();

    if (!capture.isEmpty()) {
        QTimer::singleShot(1500, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    const int result = app.exec();
    // The shell holds references into the session; it goes before AppServices tears the session down.
    dropShell();
    login.reset();
    covers.detach();
    return result;
}
