// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QKeyEvent>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>
#include <QWheelEvent>

#include "apollo/ui/debug/debug_command.hpp"
#include "apollo/ui/debug/debug_driver.hpp"
#include "apollo/ui/scene/pressable.hpp"

using namespace apollo::ui;
using namespace apollo::ui::debug;

TEST_CASE("debug commands parse as the header lists them", "[debug]") {
    auto snap = parseCommand(u"snap home");
    REQUIRE(std::get<Snap>(*snap).name == u"home");

    auto burst = std::get<Burst>(*parseCommand(u"  burst open 12 16 "));
    REQUIRE(burst.name == u"open");
    REQUIRE(burst.count == 12);
    REQUIRE(burst.ms == 16);

    auto click = std::get<Click>(*parseCommand(u"click 10 -4"));
    REQUIRE((click.x == 10 && click.y == -4));
    auto move = std::get<Move>(*parseCommand(u"move 3 4"));
    REQUIRE((move.x == 3 && move.y == 4));
    auto wheel = std::get<Wheel>(*parseCommand(u"wheel 1 2 -3"));
    REQUIRE((wheel.x == 1 && wheel.y == 2 && wheel.dy == -3));
    REQUIRE(std::get<Sleep>(*parseCommand(u"sleep 250")).ms == 250);
    REQUIRE(std::get<Type>(*parseCommand(u"type hello  big world ")).text == u"hello  big world");
}

TEST_CASE("key names map to Qt keys and modifiers", "[debug]") {
    auto space = std::get<Key>(*parseCommand(u"key Space"));
    REQUIRE(space.key == Qt::Key_Space);
    REQUIRE(space.text == u" ");
    REQUIRE((!space.ctrl && !space.shift));
    REQUIRE(std::get<Key>(*parseCommand(u"key ESCAPE")).key == Qt::Key_Escape);
    REQUIRE(std::get<Key>(*parseCommand(u"key enter")).key == Qt::Key_Return);
    REQUIRE(std::get<Key>(*parseCommand(u"key Tab")).key == Qt::Key_Tab);
    REQUIRE(std::get<Key>(*parseCommand(u"key Left")).key == Qt::Key_Left);
    REQUIRE(std::get<Key>(*parseCommand(u"key Right")).key == Qt::Key_Right);
    REQUIRE(std::get<Key>(*parseCommand(u"key Up")).key == Qt::Key_Up);
    REQUIRE(std::get<Key>(*parseCommand(u"key Down")).key == Qt::Key_Down);
    REQUIRE(std::get<Key>(*parseCommand(u"key Slash")).key == Qt::Key_Slash);
    REQUIRE(std::get<Key>(*parseCommand(u"key 7")).key == Qt::Key_7);

    auto f = std::get<Key>(*parseCommand(u"key F shift"));
    REQUIRE(f.key == Qt::Key_F);
    REQUIRE(f.text == u"F");
    REQUIRE(f.shift);
    auto l = std::get<Key>(*parseCommand(u"key l ctrl shift"));
    REQUIRE(l.key == Qt::Key_L);
    REQUIRE((l.ctrl && l.shift));
    REQUIRE(l.text.isEmpty());
}

TEST_CASE("bad debug lines are rejected, not guessed", "[debug]") {
    REQUIRE_FALSE(parseCommand(u""));
    REQUIRE_FALSE(parseCommand(u"jump 1 2"));
    REQUIRE_FALSE(parseCommand(u"snap"));
    REQUIRE_FALSE(parseCommand(u"click 1"));
    REQUIRE_FALSE(parseCommand(u"click a b"));
    REQUIRE_FALSE(parseCommand(u"burst x 3"));
    REQUIRE_FALSE(parseCommand(u"burst x -1 10"));
    REQUIRE_FALSE(parseCommand(u"sleep -5"));
    REQUIRE_FALSE(parseCommand(u"key F13"));
    REQUIRE_FALSE(parseCommand(u"key F alt"));
    REQUIRE_FALSE(parseCommand(u"type"));

    Batch b = parseBatch(QStringLiteral("snap a\n\n  \nnope\nsleep 10\r\n"));
    REQUIRE(b.commands.size() == 2);
    REQUIRE(b.errors == QStringList{QStringLiteral("nope")});
}

namespace {

void pumpUntil(const std::function<bool()>& ready, int ms = 5000) {
    QElapsedTimer t;
    t.start();
    while (!ready() && t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

class Button : public Pressable {
public:
    using Pressable::Pressable;
    int clicks = 0;
    bool everHovered = false;
};

class Catcher : public QQuickItem {
public:
    using QQuickItem::QQuickItem;
    int wheelY = 0;
    QList<int> keys;
    QString typed;
    Qt::KeyboardModifiers lastMods;

protected:
    void wheelEvent(QWheelEvent* e) override { wheelY += e->angleDelta().y(); }
    void keyPressEvent(QKeyEvent* e) override {
        keys.push_back(e->key());
        typed += e->text();
        lastMods = e->modifiers();
    }
};

struct Scene {
    QQuickWindow window;
    Catcher* catcher;
    Button* button;

    Scene() {
        window.resize(320, 200);
        catcher = new Catcher(window.contentItem());
        catcher->setSize(QSizeF(320, 200));
        catcher->setFocus(true);
        button = new Button(window.contentItem());
        button->setPosition(QPointF(20, 20));
        button->setSize(QSizeF(100, 40));
        QObject::connect(button, &Pressable::clicked, button, [b = button] { ++b->clicks; });
        QObject::connect(button, &Pressable::hoveredChanged, button, [b = button](bool h) { b->everHovered |= h; });
        window.show();
        window.requestActivate();
        pumpUntil([&] { return window.isExposed(); });
    }
};

void writeCmd(const QDir& dir, const char* text) {
    QFile f(dir.filePath("cmd.tmp"));
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(text);
    f.close();
    REQUIRE(QFile::rename(dir.filePath("cmd.tmp"), dir.filePath("cmd")));
}

bool runBatch(const QDir& dir, const char* text) {
    QFile::remove(dir.filePath("done"));
    writeCmd(dir, text);
    pumpUntil([&] { return QFile::exists(dir.filePath("done")); });
    return QFile::exists(dir.filePath("done"));
}

}  // namespace

TEST_CASE("the debug driver clicks, hovers, scrolls and types into a real window", "[debug][window]") {
    QTemporaryDir tmp;
    QDir dir(tmp.path());
    Scene s;
    DebugDriver driver(s.window, tmp.path());

    REQUIRE(runBatch(dir, "move 60 40\nclick 60 40\nmove 200 150\n"));
    REQUIRE_FALSE(QFile::exists(dir.filePath("cmd")));
    REQUIRE(s.button->clicks == 1);
    REQUIRE(s.button->everHovered);
    REQUIRE_FALSE(s.button->hovered());

    // A grab re-checks hover against the real cursor; the driver's pointer must win.
    REQUIRE(runBatch(dir, "move 60 40\nsnap hovered\nsleep 150\n"));
    REQUIRE(s.button->hovered());

    REQUIRE(runBatch(dir, "wheel 200 150 2\nwheel 200 150 -1\n"));
    REQUIRE(s.catcher->wheelY == -120);

    REQUIRE(runBatch(dir, "key Space\nkey Escape\nkey a ctrl shift\ntype Hi /x\n"));
    REQUIRE(s.catcher->keys.mid(0, 3) == QList<int>{Qt::Key_Space, Qt::Key_Escape, Qt::Key_A});
    REQUIRE(s.catcher->typed.endsWith(QStringLiteral("Hi /x")));
    REQUIRE(s.catcher->keys.size() == 3 + 5);
}

TEST_CASE("keys reach the focused item when another window has focus", "[debug][window]") {
    QTemporaryDir tmp;
    QDir dir(tmp.path());
    Scene s;
    auto* inner = new QQuickItem(s.catcher);  // focused but ignores keys, so they bubble up to the catcher
    inner->setFocus(true);
    QQuickWindow other;
    other.show();
    other.requestActivate();
    pumpUntil([&] { return other.isActive(); });
    REQUIRE(s.window.activeFocusItem() == nullptr);

    DebugDriver driver(s.window, tmp.path());
    REQUIRE(runBatch(dir, "key Enter\ntype ok\n"));
    REQUIRE(s.catcher->keys == QList<int>{Qt::Key_Return, Qt::Key_O, Qt::Key_K});
    REQUIRE(s.catcher->typed == QStringLiteral("\rok"));
}

TEST_CASE("the debug driver snaps frames and sleeps without blocking the loop", "[debug][window]") {
    QTemporaryDir tmp;
    QDir dir(tmp.path());
    Scene s;
    DebugDriver driver(s.window, tmp.path());

    int ticks = 0;
    QTimer ticker;
    QObject::connect(&ticker, &QTimer::timeout, [&] { ++ticks; });
    ticker.start(10);

    QElapsedTimer t;
    t.start();
    REQUIRE(runBatch(dir, "snap first\nsleep 200\nburst run 3 20\nbogus line\n"));
    REQUIRE(t.elapsed() >= 200);
    REQUIRE(ticks >= 10);

    QImage first(dir.filePath("first.png"));
    REQUIRE_FALSE(first.isNull());
    REQUIRE(first.size() == s.window.size() * s.window.devicePixelRatio());
    const QStringList frames = dir.entryList({QStringLiteral("run-*ms.png")}, QDir::Files, QDir::Name);
    REQUIRE(frames.size() == 3);
    REQUIRE(frames[0].startsWith(QStringLiteral("run-000-")));
    REQUIRE(frames[2].startsWith(QStringLiteral("run-002-")));
}

TEST_CASE("the debug driver starts only when APOLLO_DEBUG_DIR is set", "[debug]") {
    QQuickWindow window;
    qunsetenv("APOLLO_DEBUG_DIR");
    REQUIRE(DebugDriver::fromEnvironment(window, nullptr) == nullptr);
    QTemporaryDir tmp;
    qputenv("APOLLO_DEBUG_DIR", tmp.path().toUtf8());
    std::unique_ptr<DebugDriver> driver(DebugDriver::fromEnvironment(window, nullptr));
    qunsetenv("APOLLO_DEBUG_DIR");
    REQUIRE(driver != nullptr);
}
