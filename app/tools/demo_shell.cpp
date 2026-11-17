// SPDX-License-Identifier: AGPL-3.0-or-later
// The shell with a fake player and covers read from files, for GPU captures.
// Usage: apollo-demo-shell [--capture FILE] [--shell topbar|side] [--width N] [--style liquid|balanced|frosted]
//          [--cover FILE] [--open album|artist] [--root NAME] [--header] [--queue] [--notice TEXT]
//          [--now-playing] [--outline] [--art]
// --width sizes the shell inside the window (the capture output tiles the window to its own size).
// --art fills every page with the cover, so the glass and the scroll-edge fades have something to bend.
// --outline draws where the chrome slots are, to check layout while the components are still stubs.
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/scene/image.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/shell_layout.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override { emit notice(QStringLiteral("Mixing from this song")); }
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {
        s.playing = !s.playing;
        emit stateChanged();
    }
    void next() override {}
    void previous() override {}
    void seek(std::int64_t ms) override {
        s.positionMs = ms;
        emit stateChanged();
    }
    void jumpTo(int) override {}
    void setVolume(int percent) override {
        s.volume = percent;
        emit stateChanged();
    }
};

/// Covers are files: the id is a path. Read and decoded on a worker.
class FileCovers : public CoverLoader {
public:
    QImage get(const QString& coverArt, int) override {
        if (auto it = images_.constFind(coverArt); it != images_.constEnd()) return *it;
        if (pending_.contains(coverArt)) return {};
        pending_.insert(coverArt);
        work_.post([this, coverArt] {
            QImage image(coverArt);
            QMetaObject::invokeMethod(this, [this, coverArt, image] {
                images_.insert(coverArt, image);
                emit loaded(coverArt);
            }, Qt::QueuedConnection);
        });
        return {};
    }

private:
    QHash<QString, QImage> images_;
    QSet<QString> pending_;
    services::Executor work_;
};

void outline(QQuickItem* parent, const QRectF& rect, const QColor& color) {
    auto* box = new RoundedRect(parent);
    box->setBorder(color, 1);
    box->setPosition(rect.topLeft());
    box->setSize(rect.size());
    box->setZ(100);
}

QString firstCachedCover() {
    QDir dir(QDir::homePath() + QStringLiteral("/.cache/apollo/covers"));
    const QStringList files = dir.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    return files.isEmpty() ? QString() : dir.filePath(files.first());
}

Dest::Kind kindNamed(const QString& name) {
    for (const RailItem& item : railItems()) {
        if (name.compare(QLatin1StringView(item.label), Qt::CaseInsensitive) == 0) return item.kind;
    }
    return name.compare(QStringLiteral("settings"), Qt::CaseInsensitive) == 0 ? Dest::Kind::Settings : Dest::Kind::Home;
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

    GlassPrefs glass;
    const QString style = value("--style");
    glass.set(style == "liquid" ? GlassStyle::Liquid : style == "frosted" ? GlassStyle::Frosted : GlassStyle::Balanced, false);
    const ShellLayout layout = value("--shell") == "side" ? ShellLayout::Islands : ShellLayout::TopBar;
    const QString cover = value("--cover").isEmpty() ? firstCachedCover() : QFileInfo(value("--cover")).absoluteFilePath();

    FakePlayer player;
    player.s.queue = {Song{.id = "s1", .title = "Come Together", .artist = "The Beatles", .album = "Abbey Road",
                           .coverArt = cover.toStdString(), .durationSec = 259}};
    player.s.index = 0;
    player.s.positionMs = 74'000;
    player.s.durationMs = 259'000;
    player.s.volume = 0;
    FileCovers covers;

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Surface2);
    window.resize(1280, 820);

    AppShell shell(glass, covers, player, layout);
    shell.setParentItem(window.contentItem());
    const double fixedWidth = value("--width").toDouble();
    auto size = [&] {
        const QSizeF room = window.contentItem()->size();
        shell.setSize(QSizeF(fixedWidth > 0 ? fixedWidth : room.width(), room.height()));
    };
    QObject::connect(window.contentItem(), &QQuickItem::widthChanged, &shell, size);
    QObject::connect(window.contentItem(), &QQuickItem::heightChanged, &shell, size);
    shell.setClip(true);

    if (has("--art")) {
        shell.setPageFactory([&covers, cover](const Dest& dest, QQuickItem* parent) -> Page* {
            Page* page = placeholderPages()(dest, parent);
            auto* art = new Image(page);
            art->setZ(-1);
            auto fill = [art, page] {
                art->setPosition(QPointF(0, page->chromeTop()));
                art->setSize(QSizeF(page->width(), page->height() - page->chromeTop()));
            };
            QObject::connect(page, &QQuickItem::widthChanged, art, fill);
            QObject::connect(page, &QQuickItem::heightChanged, art, fill);
            QObject::connect(page, &Page::chromeChanged, art, fill);
            auto show = [&covers, art, cover] { art->setImage(covers.get(cover, 1200)); };
            QObject::connect(&covers, &CoverLoader::loaded, art, show);
            show();
            return page;
        });
    }
    if (const QString root = value("--root"); !root.isEmpty()) shell.root(Dest{kindNamed(root), {}});
    if (value("--open") == "album") shell.open(Dest{Dest::Kind::Album, QStringLiteral("al-1")});
    if (value("--open") == "artist") shell.open(Dest{Dest::Kind::Artist, QStringLiteral("ar-1")});
    QObject headerOwner;
    if (has("--header")) {
        auto* header = new QQuickItem;
        header->setImplicitHeight(64);
        auto* title = new Text(QStringLiteral("Glass header"), type::title(), colors::OnBg, header);
        title->setPosition(QPointF(22, 20));
        shell.claimHeader(&headerOwner, header);
    }
    if (has("--queue")) shell.setQueueOpen(true);
    if (const QString notice = value("--notice"); !notice.isEmpty()) {
        QTimer::singleShot(200, &shell, [&shell, notice] { shell.showNotice(notice); });
    }
    if (has("--now-playing")) shell.setNowPlaying(true);

    window.show();
    size();
    if (has("--outline")) {
        QTimer::singleShot(100, &shell, [&shell] {
            const QSizeF s = shell.size();
            const ShellLayout l = shell.shellLayout();
            outline(&shell, shell_geometry::pages(s, l), QColor(0x40, 0xC0, 0xFF));
            outline(&shell, shell_geometry::playerBar(s), QColor(0xFF, 0x60, 0x60));
            outline(&shell, shell_geometry::queue(s, l), QColor(0x60, 0xFF, 0x60));
            if (l == ShellLayout::TopBar) {
                outline(&shell, QRectF(shell_geometry::topNav(s, QSizeF(640, shell_metrics::TOP_NAV_HEIGHT)),
                                       QSizeF(640, shell_metrics::TOP_NAV_HEIGHT)), QColor(0xFF, 0xD0, 0x40));
            } else {
                const QSizeF rail(shell_metrics::CAPSULE_WIDTH, 420);
                outline(&shell, QRectF(shell_geometry::rail(s, rail), rail), QColor(0xFF, 0xD0, 0x40));
            }
            outline(&shell, QRectF(0, shell.chromeTop(), s.width(), 1), QColor(0xFF, 0x40, 0xFF));
        });
    }
    if (const QString capture = value("--capture"); !capture.isEmpty()) {
        QTimer::singleShot(1500, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
