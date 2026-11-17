// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QDir>
#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QPointF>
#include <QString>
#include <deque>
#include <functional>
#include <vector>

class QQuickItem;
class QQuickWindow;

namespace apollo::ui {

/// Development aid, started only when APOLLO_DEBUG_DIR is set: a script writes commands into <dir>/cmd, one per
/// line, and the driver runs them against the real window, then creates <dir>/done. Commands (as the the old app
/// DebugDriver): `snap NAME` (GPU grab to <dir>/NAME.png), `burst NAME COUNT MS`, `click X Y`, `move X Y`,
/// `wheel X Y DY`, `key NAME [ctrl] [shift]`, `type TEXT`, `sleep MS`.
class DebugDriver : public QObject {
    Q_OBJECT
public:
    DebugDriver(QQuickWindow& window, const QString& dir, QObject* parent = nullptr);
    /// Starts a driver when APOLLO_DEBUG_DIR is set; null otherwise.
    static DebugDriver* fromEnvironment(QQuickWindow& window, QObject* parent);

private:
    struct Frame {
        QImage image;
        qint64 ms;
    };
    /// One unit of work; returns how long to wait (ms) before the next one runs.
    using Step = std::function<int()>;

    void poll();
    void startBatch(const QString& text);
    void runNext();
    void finishBatch();
    void mouse(int type, QPointF at, Qt::MouseButton button, Qt::MouseButtons buttons);
    void wheel(QPointF at, int notches);
    void key(int key, const QString& text, Qt::KeyboardModifiers modifiers);
    void snap(const QString& name);
    QImage grab();
    QQuickItem* focusTarget() const;

    QQuickWindow& window_;
    QDir dir_;
    std::deque<Step> steps_;
    bool running_ = false;
    std::vector<Frame> frames_;
    QElapsedTimer burstClock_;
    QPointF pointer_;
    bool hasPointer_ = false;
};

}  // namespace apollo::ui
