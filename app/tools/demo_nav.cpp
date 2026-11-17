// SPDX-License-Identifier: AGPL-3.0-or-later
// Visual check for the navigation: the top nav with labels and compact, and the side rail, over a cover.
// Usage: apollo-demo-nav [--capture out.png] [--style liquid|balanced|frosted] [--cover file.jpg] [--move]
// --move changes every selection just before the capture (120 ms before it), to film the drop mid-move with
// APOLLO_SLOWMO=8.
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>

#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/scene/image.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/shell/nav.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo::ui;

namespace {
class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

QString firstCover() {
    const QDir dir(QDir::homePath() + "/.cache/apollo/covers");
    const QStringList files = dir.entryList({"*.jpg"}, QDir::Files, QDir::Name);
    return files.isEmpty() ? QString() : dir.filePath(files.first());
}
}  // namespace

int main(int argc, char** argv) {
    // Read the flags before QGuiApplication, which takes --style for itself.
    QString capture;
    QString cover;
    bool move = false;
    GlassStyle style = GlassStyle::Balanced;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        const QString value = i + 1 < argc ? QString::fromLocal8Bit(argv[i + 1]) : QString();
        if (arg == "--move") move = true;
        if (arg == "--capture") capture = value;
        if (arg == "--cover") cover = value;
        if (arg == "--style") style = value == "liquid" ? GlassStyle::Liquid : value == "frosted" ? GlassStyle::Frosted : GlassStyle::Balanced;
    }
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();
    if (cover.isEmpty()) cover = firstCover();

    GlassPrefs prefs;
    prefs.set(style, false);
    NoCovers covers;
    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(1280, 820);
    QQuickItem* root = window.contentItem();

    auto* pages = new QQuickItem(root);
    pages->setSize(QSizeF(1280, 820));
    auto* ground = new RoundedRect(pages);
    ground->setColor(colors::Bg);
    ground->setSize(pages->size());
    auto* art = new Image(pages);
    art->setImage(QImage(cover));
    art->setSize(pages->size());

    auto* chrome = new QQuickItem(root);
    chrome->setSize(pages->size());
    Backdrop backdrop(pages, chrome);
    UiContext ui{prefs, covers, backdrop, backdrop};

    auto* wide = new TopNav(ui, chrome);
    wide->setPosition(QPointF((1280 - wide->width()) / 2, 12));
    auto* compact = new TopNav(ui, chrome);
    compact->setLabels(false);
    compact->setSelected(Dest::Kind::Settings);
    compact->setPosition(QPointF((1280 - compact->width()) / 2, 96));
    auto* rail = new Rail(ui, chrome);
    rail->setPosition(QPointF(12, 180));
    QObject::connect(wide, &TopNav::selected, wide, &TopNav::setSelected);
    QObject::connect(compact, &TopNav::selected, compact, &TopNav::setSelected);
    QObject::connect(rail, &Rail::selected, rail, &Rail::setSelected);

    window.show();
    if (move) {
        QTimer::singleShot(900, &window, [&] {
            wide->setSelected(Dest::Kind::Favourites);
            compact->setSelected(Dest::Kind::Home);
            rail->setSelected(Dest::Kind::Equalizer);
        });
    }
    if (!capture.isEmpty()) {
        QTimer::singleShot(move ? 1020 : 1000, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
