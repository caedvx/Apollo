// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/debug/debug_driver.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <QWheelEvent>

#include "apollo/ui/debug/debug_command.hpp"

namespace apollo::ui {

namespace {
constexpr int POLL_MS = 50;
constexpr int PRESS_MS = 40;  // between press and release of a click, as the the old app driver
constexpr int NOTCH = 120;    // QWheelEvent angle units per wheel notch

template <class... F>
struct Overloaded : F... {
    using F::operator()...;
};
}  // namespace

DebugDriver::DebugDriver(QQuickWindow& window, const QString& dir, QObject* parent)
    : QObject(parent), window_(window), dir_(dir) {
    dir_.mkpath(QStringLiteral("."));
    auto* timer = new QTimer(this);
    timer->setInterval(POLL_MS);
    connect(timer, &QTimer::timeout, this, &DebugDriver::poll);
    timer->start();
}

DebugDriver* DebugDriver::fromEnvironment(QQuickWindow& window, QObject* parent) {
    const QString dir = qEnvironmentVariable("APOLLO_DEBUG_DIR");
    if (dir.isEmpty()) return nullptr;
    qInfo("debug: driving the window from %s/cmd", qPrintable(dir));
    return new DebugDriver(window, dir, parent);
}

void DebugDriver::poll() {
    // Wait for the first frame: grabbing or sending input to an unexposed window does nothing useful.
    if (running_ || !window_.isExposed()) return;
    QFile file(dir_.filePath(QStringLiteral("cmd")));
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) return;
    const QString text = QString::fromUtf8(file.readAll());
    file.close();
    file.remove();
    startBatch(text);
}

void DebugDriver::startBatch(const QString& text) {
    QFile::remove(dir_.filePath(QStringLiteral("done")));
    const debug::Batch batch = debug::parseBatch(text);
    for (const QString& bad : batch.errors) qWarning("debug: skipped \"%s\"", qPrintable(bad));

    // Each command becomes one or more steps; a step returns how long to wait before the next one.
    for (const debug::Command& command : batch.commands) {
        std::visit(
            Overloaded{
                [this](const debug::Snap& c) { steps_.push_back([this, c] { snap(c.name); return 0; }); },
                [this](const debug::Burst& c) {
                    steps_.push_back([this] {
                        frames_.clear();
                        burstClock_.start();
                        return 0;
                    });
                    // Grab raw frames now and encode afterwards, so saving PNGs doesn't stall the animation.
                    for (int i = 0; i < c.count; ++i) {
                        steps_.push_back([this, c] {
                            const qint64 ms = burstClock_.elapsed();
                            frames_.push_back({grab(), ms});
                            return c.ms;
                        });
                    }
                    steps_.push_back([this, c] {
                        for (std::size_t i = 0; i < frames_.size(); ++i) {
                            const QString file = QStringLiteral("%1-%2-%3ms.png")
                                                     .arg(c.name)
                                                     .arg(i, 3, 10, QLatin1Char('0'))
                                                     .arg(frames_[i].ms);
                            frames_[i].image.save(dir_.filePath(file));
                        }
                        frames_.clear();
                        return 0;
                    });
                },
                [this](const debug::Click& c) {
                    const QPointF at(c.x, c.y);
                    steps_.push_back([this, at] {
                        mouse(QEvent::MouseMove, at, Qt::NoButton, Qt::NoButton);
                        mouse(QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton);
                        return PRESS_MS;
                    });
                    steps_.push_back([this, at] {
                        mouse(QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton);
                        return 0;
                    });
                },
                [this](const debug::Move& c) {
                    steps_.push_back([this, c] {
                        mouse(QEvent::MouseMove, QPointF(c.x, c.y), Qt::NoButton, Qt::NoButton);
                        return 0;
                    });
                },
                [this](const debug::Wheel& c) {
                    steps_.push_back([this, c] {
                        mouse(QEvent::MouseMove, QPointF(c.x, c.y), Qt::NoButton, Qt::NoButton);
                        wheel(QPointF(c.x, c.y), c.dy);
                        return 0;
                    });
                },
                [this](const debug::Key& c) {
                    Qt::KeyboardModifiers mods;
                    if (c.ctrl) mods |= Qt::ControlModifier;
                    if (c.shift) mods |= Qt::ShiftModifier;
                    steps_.push_back([this, c, mods] {
                        key(c.key, c.text, mods);
                        return 0;
                    });
                },
                [this](const debug::Type& c) {
                    steps_.push_back([this, c] {
                        for (const QChar ch : c.text) {
                            // Qt's key codes for Latin-1 are the upper-case character; the text is what gets typed.
                            const char16_t up = ch.toUpper().unicode();
                            key(up < 0x100 ? int(up) : int(Qt::Key_unknown), QString(ch), Qt::NoModifier);
                        }
                        return 0;
                    });
                },
                [this](const debug::Sleep& c) { steps_.push_back([c] { return c.ms; }); },
            },
            command);
    }
    running_ = true;
    runNext();
}

void DebugDriver::runNext() {
    if (steps_.empty()) {
        finishBatch();
        return;
    }
    Step step = std::move(steps_.front());
    steps_.pop_front();
    // Even a zero wait goes back through the event loop, so queued work and repaints settle between commands
    // and a long batch never freezes the window.
    QTimer::singleShot(step(), this, &DebugDriver::runNext);
}

void DebugDriver::finishBatch() {
    running_ = false;
    QFile done(dir_.filePath(QStringLiteral("done")));
    if (done.open(QIODevice::WriteOnly)) done.write("ok");
}

void DebugDriver::mouse(int type, QPointF at, Qt::MouseButton button, Qt::MouseButtons buttons) {
    pointer_ = at;
    hasPointer_ = true;
    QMouseEvent event(static_cast<QEvent::Type>(type), at, window_.mapToGlobal(at), button, buttons,
                      QGuiApplication::keyboardModifiers());
    QCoreApplication::sendEvent(&window_, &event);
}

void DebugDriver::wheel(QPointF at, int notches) {
    // AWT counts notches towards the user as positive; Qt's angleDelta is positive away from the user.
    const QPoint angle(0, -notches * NOTCH);
    QWheelEvent event(at, window_.mapToGlobal(at), QPoint(), angle, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                      false);
    QCoreApplication::sendEvent(&window_, &event);
}

void DebugDriver::key(int key, const QString& text, Qt::KeyboardModifiers modifiers) {
    QKeyEvent press(QEvent::KeyPress, key, modifiers, text);
    QKeyEvent release(QEvent::KeyRelease, key, modifiers, text);
    if (window_.activeFocusItem()) {
        QCoreApplication::sendEvent(&window_, &press);
        QCoreApplication::sendEvent(&window_, &release);
        return;
    }
    // A window that isn't the focus window (gpu-capture's silent workspace) has no active focus item, so the window
    // would drop the key. Deliver it the way the window would: to the focused item, then up its parents until one
    // accepts it.
    for (QKeyEvent* event : {&press, &release}) {
        for (QQuickItem* item = focusTarget(); item; item = item->parentItem()) {
            event->setAccepted(true);
            QCoreApplication::sendEvent(item, event);
            if (event->isAccepted()) break;
        }
    }
}

QQuickItem* DebugDriver::focusTarget() const {
    // Follow focus from scope to scope: each focus scope remembers which child has focus inside it.
    QQuickItem* item = window_.contentItem();
    while (item && item->isFocusScope() && item->scopedFocusItem()) item = item->scopedFocusItem();
    return item;
}

QImage DebugDriver::grab() {
    QImage frame = window_.grabWindow();
    // Grabbing re-checks hover against the real cursor, which is nowhere near a headless window, and clears it.
    // Put the driver's pointer back so the next command and frame still see the hover.
    if (hasPointer_) mouse(QEvent::MouseMove, pointer_, Qt::NoButton, Qt::NoButton);
    return frame;
}

void DebugDriver::snap(const QString& name) {
    const QImage frame = grab();
    if (frame.isNull() || !frame.save(dir_.filePath(name + QStringLiteral(".png"))))
        qWarning("debug: snap %s failed", qPrintable(name));
}

}  // namespace apollo::ui
