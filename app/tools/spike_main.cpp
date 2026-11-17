// SPDX-License-Identifier: AGPL-3.0-or-later
// Stack check for Plan 3: custom items, Geist text, glass over a live backdrop, GPU capture.
// Usage: apollo-spike [--capture out.png] [--glass liquid|balanced|frosted] [--cover file.jpg]
// (not --style: QGuiApplication takes that one for itself)
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>
#include <memory>

#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/scene/image.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo::ui;

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    QString capture, cover;
    GlassStyle style = GlassStyle::Balanced;
    const QStringList args = app.arguments();
    for (qsizetype i = 1; i + 1 < args.size(); ++i) {
        if (args[i] == "--capture") capture = args[i + 1];
        if (args[i] == "--cover") cover = args[i + 1];
        if (args[i] == "--glass") style = args[i + 1] == "liquid" ? GlassStyle::Liquid : args[i + 1] == "frosted" ? GlassStyle::Frosted : GlassStyle::Balanced;
    }

    GlassPrefs prefs;
    prefs.set(style, false);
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
    art->setPosition(QPointF(40, 40));
    art->setSize(QSizeF(560, 560));
    for (int i = 0; i < 12; ++i) {
        auto* line = new Text(QStringLiteral("Line %1 — the quick brown fox jumps over the lazy dog").arg(i), type::title(), colors::OnBg, pages);
        line->setPosition(QPointF(640, 40 + i * 44));
    }
    auto* swatch = new RoundedRect(pages);
    swatch->setColor(QColor(0xE0, 0x40, 0x40));
    swatch->setRadius(12);
    swatch->setPosition(QPointF(640, 600));
    swatch->setSize(QSizeF(200, 120));

    auto* chrome = new QQuickItem(root);
    chrome->setSize(QSizeF(1280, 820));
    Backdrop backdrop(pages, chrome);

    auto* bar = new Glass(backdrop, prefs, GlassKind::Panel, 42, chrome);
    bar->setPosition(QPointF(200, 690));
    bar->setSize(QSizeF(880, 84));
    auto* title = new Text("Come Together", type::body(), colors::OnBg, bar);
    title->setPosition(QPointF(32, 22));
    auto* artist = new Text("The Beatles · 4:19", type::detail(), colors::OnBgMuted, bar);
    artist->setPosition(QPointF(32, 44));

    auto* card = new Glass(backdrop, prefs, GlassKind::Card, 14, chrome);
    card->setPosition(QPointF(380, 120));
    card->setSize(QSizeF(420, 220));
    auto* heading = new Text("Glass card", type::display(), colors::OnBg, card);
    heading->setPosition(QPointF(24, 20));
    auto* mono = new Text("44.1 kHz · 16 bit · 1411 kbps", type::num(), colors::OnBgMuted, card);
    mono->setPosition(QPointF(24, 64));

    auto* orb = new Glass(backdrop, prefs, GlassKind::Orb, 32, chrome);
    orb->setPosition(QPointF(120, 380));
    orb->setSize(QSizeF(64, 64));

    auto* chip = new RoundedRect(chrome);
    chip->setColor(colors::Glass);
    chip->setBorder(colors::Outline, 1);
    chip->setRadius(14);
    chip->setPosition(QPointF(900, 620));
    chip->setSize(QSizeF(160, 28));

    window.show();
    if (!capture.isEmpty()) {
        QTimer::singleShot(800, &window, [&] {
            QImage frame = window.grabWindow();
            frame.save(capture);
            app.quit();
        });
    }
    return app.exec();
}
