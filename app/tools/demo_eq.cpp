// SPDX-License-Identifier: AGPL-3.0-or-later
// The Equalizer page inside the real shell, for GPU captures. Profiles are copies of ~/.config/apollo/eq/*.json in a
// temporary directory (the originals are only read), plus two made-up ones; the audio sink is a fake that does
// nothing, and the config lives in memory.
// Usage: apollo-demo-eq [--capture FILE] [--per-ear] [--right] [--manual] [--off] [--empty] [--none]
//          [--dialog import|import-failed|rename] [--menu] [--drag] [--scroll] [--width N]
//   --per-ear   split the edited profile's ears and change the right one (--right edits it)
//   --manual    auto preamp off (the preamp box shows); --off  EQ switched off
//   --empty     no profiles at all; --none  nothing bound to this output and nothing picked
//   --drag      holds a graph handle mid-drag; --scroll  scrolls the filter list to its end
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <clocale>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/eq/eq_controller.hpp"
#include "apollo/services/eq/eq_store.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/eq/eq_dialogs.hpp"
#include "apollo/ui/eq/eq_graph.hpp"
#include "apollo/ui/eq/eq_page.hpp"
#include "apollo/ui/eq/eq_rows.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/shell/page_registry.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

class IdlePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t) override {}
    void jumpTo(int) override {}
    void setVolume(int) override {}
};

class NoApi : public SubsonicApi {
public:
    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string&) override { throw ApiError{"unused"}; }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
    std::vector<Playlist> getPlaylists() override { return {}; }
    PlaylistWithSongs getPlaylist(const std::string&) override { throw ApiError{"unused"}; }
    Starred getStarred() override { return {}; }
};

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

/// Never reaches any audio.
class SilentSink : public services::EqSink {
public:
    void setEq(const std::optional<EqProfile>&, bool) override {}
};

const char* const DEMO_HD600 =
    "Preamp: -6.4 dB\n"
    "Filter 1: ON LSC Fc 105 Hz Gain 6.0 dB Q 0.70\n"
    "Filter 2: ON PK Fc 180 Hz Gain -2.1 dB Q 0.55\n"
    "Filter 3: ON PK Fc 2950 Hz Gain 3.4 dB Q 2.10\n"
    "Filter 4: ON PK Fc 5900 Hz Gain -3.9 dB Q 3.60\n"
    "Filter 5: ON HSC Fc 10000 Hz Gain -1.5 dB Q 0.70\n";
const char* const DEMO_IEM =
    "Preamp: -3.0 dB\n"
    "Filter 1: ON PK Fc 40 Hz Gain -2.5 dB Q 0.90\n"
    "Filter 2: ON PK Fc 1300 Hz Gain 2.0 dB Q 1.20\n"
    "Filter 3: OFF PK Fc 8000 Hz Gain 4.0 dB Q 4.00\n";

void press(QQuickItem* item, QEvent::Type type, QPointF scene) {
    QMouseEvent event(type, item->mapFromScene(scene), scene, scene, Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(item, &event);
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    const QStringList args = app.arguments();
    auto value = [&](const char* flag) {
        qsizetype at = args.indexOf(QLatin1StringView(flag));
        return at >= 0 && at + 1 < args.size() ? args[at + 1] : QString();
    };
    auto has = [&](const char* flag) { return args.contains(QLatin1StringView(flag)); };

    // Copies of the owner's profiles; the originals are never written.
    QTemporaryDir dir;
    if (!has("--empty")) {
        const QDir real(QDir::homePath() + "/.config/apollo/eq");
        for (const QString& name : real.entryList({"*.json"}, QDir::Files)) QFile::copy(real.filePath(name), dir.filePath(name));
    }
    services::EqStore store(dir.path().toStdString());
    if (!has("--empty")) {
        for (auto [text, name] : {std::pair{DEMO_HD600, "HD600 (demo)"}, std::pair{DEMO_IEM, "Moondrop Aria (demo)"}}) {
            if (auto p = EqProfile::parse(text, name)) store.save(*p);
        }
    }

    const std::string output = "pipewire:alsa_output.usb-Topping_D10s-00.analog-stereo";
    services::Config config;
    config.eqEnabled = !has("--off");
    config.eqAutoPreamp = !has("--manual");
    const auto profiles = store.list();
    // Bind the owner's own profile (or the first) to this output, as the real app would have it.
    if (!profiles.empty() && !has("--none")) {
        const auto real = std::ranges::find_if(profiles, [](const EqProfile& p) { return p.name.find("(demo)") == std::string::npos; });
        config.eqBindings[output] = (real != profiles.end() ? *real : profiles.front()).id;
    }
    SilentSink sink;
    services::EqController eq(store, sink, output, [&] { return config; }, [&](const services::Config& c) { config = c; });

    NoApi api;
    services::Executor work(1);
    LibraryData library(api, work);
    IdlePlayer player;
    player.s.volume = 0;
    NoCovers covers;
    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, false);

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);

    AppShell shell(glass, covers, player, ShellLayout::TopBar);
    shell.setParentItem(window.contentItem());
    const double fixedWidth = value("--width").toDouble();
    auto size = [&] {
        const QSizeF room = window.contentItem()->size();
        shell.setSize(QSizeF(fixedWidth > 0 ? fixedWidth : room.width(), room.height()));
    };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);
    shell.setClip(true);

    PageEnv env{.ui = shell.ui(),
                .player = player,
                .api = api,
                .library = library,
                .open = [&shell](Dest dest) { shell.open(dest); },
                .back = [&shell] { shell.back(); },
                .notice = [&shell](const QString& text) { shell.showNotice(text); },
                .shell = &shell,
                .eq = &eq};
    shell.setPageFactory(makePages(env));
    shell.root(Dest{Dest::Kind::Equalizer, {}});

    window.show();
    size();

    QTimer::singleShot(500, &shell, [&] {
        auto* page = shell.findChild<EqPage*>();
        if (!page) return;
        if (has("--per-ear") && page->editing()) {
            page->splitEars();
            if (const EqProfile* p = page->editing(); p && p->right && !p->right->filters.empty()) {
                EqProfile changed = *p;
                for (EqFilter& f : changed.right->filters) f.gainDb = f.gainDb * 0.4 - 1.5;
                eq.update(changed);
            }
            if (has("--right")) page->setEar(EqPage::Ear::Right);
        }
        const QString dialog = value("--dialog");
        if (dialog.startsWith("import")) {
            page->openPasteDialog();
            if (auto* d = window.contentItem()->findChild<ImportDialog*>()) {
                if (dialog == "import-failed") {
                    d->setText("Filter Settings file\n\nRoom EQ V5.20\nDated: some day\n\nNotes:\nnothing useful here");
                    d->confirm();
                } else if (dialog == "import") {
                    d->nameField()->setText("HD650");
                    d->setText(DEMO_HD600);
                }
            }
        } else if (dialog == "rename" && !page->profileRows().empty()) {
            RenameDialog::open(shell.ui(), page, page->profileRows().front()->label(), [](const QString&) {});
        }
        if (has("--menu") && !page->profileRows().empty()) {
            ProfileRow* row = page->profileRows().front();
            page->openMenu(eq.profiles().front().id, row->mapToScene(QPointF(row->width() * 0.6, row->height() * 0.5)));
        }
        if (has("--drag")) {
            if (QQuickItem* handle = page->graph()->handle(2)) {
                const QPointF from = handle->mapToScene(QPointF(8, 8));
                press(handle, QEvent::MouseButtonPress, from);
                press(handle, QEvent::MouseMove, from + QPointF(-60, -70));
            }
        }
        if (has("--scroll") && !page->filterRows().empty()) {
            auto* list = qobject_cast<ScrollView*>(page->filterRows().front()->parentItem()->parentItem());
            if (list) list->scrollTo(list->maxOffset());
        }
    });

    if (const QString capture = value("--capture"); !capture.isEmpty()) {
        QTimer::singleShot(1800, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
