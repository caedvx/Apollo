// SPDX-License-Identifier: AGPL-3.0-or-later
// Every control in its states (hovered, pressed, selected, checked set programmatically) over a cover.
// Usage: apollo-demo-controls [--capture out.png] [--style liquid|balanced|frosted] [--cover file.jpg]
#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QImage>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <clocale>
#include <functional>
#include <vector>

#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/scene/image.hpp"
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

void hover(QQuickItem* item) {
    const QPointF at(item->width() / 2, item->height() / 2);
    QHoverEvent event(QEvent::HoverEnter, at, at, at);
    QCoreApplication::sendEvent(item, &event);
}

void press(QQuickItem* item) {
    const QPointF at(item->width() / 2, item->height() / 2);
    QMouseEvent event(QEvent::MouseButtonPress, at, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(item, &event);
}

/// Lays items left to right with a caption under each.
class Row {
public:
    Row(QQuickItem* parent, double x, double y, const QString& title) : parent_(parent), x_(x + 150), y_(y) {
        auto* label = new Text(title, type::label(), colors::OnBgMuted, parent);
        label->setPosition(QPointF(x, y + 8));
    }
    template <typename T>
    T* add(T* item, const QString& caption, double gap = 28) {
        item->setParentItem(parent_);
        item->setPosition(QPointF(x_, y_));
        auto* text = new Text(caption, type::detail(), colors::Faint, parent_);
        text->setPosition(QPointF(x_, y_ + item->height() + 6));
        x_ += std::max(item->width(), text->implicitWidth()) + gap;
        return item;
    }

private:
    QQuickItem* parent_;
    double x_;
    double y_;
};

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    QString capture;
    QString cover;
    GlassStyle style = GlassStyle::Balanced;
    const QStringList args = app.arguments();
    for (qsizetype i = 1; i + 1 < args.size(); ++i) {
        if (args[i] == "--capture") capture = args[i + 1];
        if (args[i] == "--cover") cover = args[i + 1];
        if (args[i] == "--style") style = args[i + 1] == "liquid" ? GlassStyle::Liquid : args[i + 1] == "frosted" ? GlassStyle::Frosted : GlassStyle::Balanced;
    }
    if (cover.isEmpty()) {
        const QDir covers(QDir::homePath() + "/.cache/apollo/covers");
        const QStringList files = covers.entryList({"*.jpg"}, QDir::Files, QDir::Name);
        if (!files.isEmpty()) cover = covers.filePath(files.first());
    }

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
    auto* art = new Image(pages);
    art->setImage(QImage(cover));
    art->setSize(pages->size());

    auto* chrome = new QQuickItem(root);
    chrome->setSize(QSizeF(1280, 820));
    Backdrop backdrop(pages, chrome);
    UiContext ui{prefs, covers, backdrop, backdrop};

    auto* panel = new Glass(backdrop, prefs, GlassKind::DensePanel, 30, chrome);
    panel->setPosition(QPointF(40, 40));
    panel->setSize(QSizeF(1200, 620));
    std::vector<std::function<void()>> states;

    double y = 28;
    const double left = 28;
    auto rule = [&] {
        auto* line = new Hairline(panel);
        line->setPosition(QPointF(left, y - 14));
        line->setWidth(1200 - 2 * left);
    };

    {
        Row row(panel, left, y, "THIN SLIDER");
        auto* a = row.add(new ThinSlider(ui), "value 0.4");
        a->setSize(QSizeF(200, 16));
        a->setValue(0.4);
        auto* b = row.add(new ThinSlider(ui), "hovered 0.7");
        b->setSize(QSizeF(200, 16));
        b->setValue(0.7);
        auto* c = row.add(new ThinSlider(ui), "dragging, muted colours");
        c->setSize(QSizeF(200, 16));
        c->setValue(0.25);
        c->setColors(colors::OnBgMuted, colors::white(0.08));
        states.push_back([b] { hover(b); });
        states.push_back([c] { press(c); });
        y += 70;
    }
    rule();
    {
        Row row(panel, left, y, "PILL BUTTON");
        row.add(new PillButton(ui, "Connect", true), "primary");
        states.push_back([b = row.add(new PillButton(ui, "Connect", true), "hovered")] { hover(b); });
        states.push_back([b = row.add(new PillButton(ui, "Connect", true), "pressed")] { press(b); });
        row.add(new PillButton(ui, "Play all", true, "play_arrow"), "icon");
        row.add(new PillButton(ui, "Shuffle", false, "shuffle"), "secondary");
        states.push_back([b = row.add(new PillButton(ui, "Cancel", false), "secondary hovered")] { hover(b); });
        auto* tinted = row.add(new PillButton(ui, "Mix this", true), "custom colours");
        tinted->setColors(colors::Warning, colors::Bg);
        y += 80;
    }
    rule();
    {
        Row row(panel, left, y, "ICON BUTTON");
        row.add(new IconButton(ui, "favorite_border", "Love"), "normal");
        states.push_back([b = row.add(new IconButton(ui, "queue_music", "Queue"), "hovered")] { hover(b); });
        row.add(new IconButton(ui, "lyrics", "Lyrics"), "selected")->setSelected(true);
        row.add(new IconButton(ui, "equalizer", "EQ"), "selected, no highlight")->setSelected(true, false);
        auto* muted = row.add(new IconButton(ui, "shuffle", "Shuffle"), "muted tint");
        muted->setTint(colors::OnBgMuted);
        states.push_back([b = row.add(new IconButton(ui, "skip_next", "Next"), "pressed")] { press(b); });
        row.add(new IconButton(ui, "more_vert", "More", nullptr, 28, 16), "28 / 16");
        y += 76;
    }
    rule();
    {
        Row row(panel, left, y, "PLAY BUTTON");
        row.add(new PlayButton(ui), "paused");
        row.add(new PlayButton(ui), "playing")->setPlaying(true);
        states.push_back([b = row.add(new PlayButton(ui), "hovered")] { hover(b); });
        states.push_back([b = row.add(new PlayButton(ui), "pressed")] { press(b); });
        row.add(new PlayButton(ui, 56), "56 px")->setPlaying(true);
        y += 100;
    }
    rule();
    {
        Row row(panel, left, y, "SWITCH");
        row.add(new Switch(ui), "off");
        row.add(new Switch(ui), "on")->setChecked(true);
        auto* sliding = row.add(new Switch(ui), "toggled after start");
        states.push_back([sliding] { sliding->setChecked(true); });
        Row seg(panel, left + 520, y, "SEGMENTED");
        seg.add(new Segmented(ui, {"Frosted", "Balanced", "Liquid"}), "first")->setSelected(0);
        seg.add(new Segmented(ui, {"Top bar", "Side rail"}), "last")->setSelected(1);
        y += 70;
    }
    rule();
    {
        Row row(panel, left, y, "TEXT ENTRY");
        row.add(new NumberBox(ui, "dB"), "number box")->setValue(-3.456);
        auto* hz = row.add(new NumberBox(ui, "Hz"), "number box");
        hz->setValue(1000);
        row.add(new TextField(ui, "Server address"), "placeholder")->setWidth(220);
        auto* filled = row.add(new TextField(ui, "Username"), "filled");
        filled->setText("caedvx");
        filled->setWidth(180);
        auto* secret = row.add(new TextField(ui, "Password", true), "password, focused");
        secret->setText("hunter22");
        secret->setWidth(180);
        states.push_back([secret] { secret->focusField(); });
        y += 76;
    }
    rule();
    {
        Row row(panel, left, y, "HOVER BACKGROUND");
        for (bool hovered : {false, true}) {
            auto* item = new Pressable;
            item->setSize(QSizeF(260, 36));
            new HoverBackground(item);
            auto* text = new Text("Come Together · The Beatles", type::body(), colors::OnBg, item);
            text->setPosition(QPointF(12, (36 - text->implicitHeight()) / 2));
            row.add(item, hovered ? "hovered" : "normal");
            if (hovered) states.push_back([item] { hover(item); });
        }
    }

    // Play buttons straight over the cover, as in the player bar.
    auto* bare = new PlayButton(ui, 38, chrome);
    bare->setPosition(QPointF(80, 700));
    bare->setPlaying(true);
    auto* big = new PlayButton(ui, 64, chrome);
    big->setPosition(QPointF(160, 690));

    // The compositor may tile the window bigger than asked; keep the art and the backdrop covering all of it.
    auto fit = [&] {
        const QSizeF size(window.width(), window.height());
        pages->setSize(size);
        art->setSize(size);
        chrome->setSize(size);
    };
    QObject::connect(&window, &QWindow::widthChanged, fit);
    QObject::connect(&window, &QWindow::heightChanged, fit);
    window.show();
    // States go on after the first frame, the way a user would reach them.
    QTimer::singleShot(200, &window, [&] {
        for (auto& apply : states) apply();
    });
    if (!capture.isEmpty()) {
        QTimer::singleShot(1000, &window, [&] {
            window.grabWindow().save(capture);
            app.quit();
        });
    }
    return app.exec();
}
