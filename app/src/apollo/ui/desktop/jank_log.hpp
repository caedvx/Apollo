// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <functional>

class QQuickWindow;

namespace apollo::ui {

/// Development only (APOLLO_JANK): logs every frame that took long enough to be seen as a stutter, as
/// "JANK <ms>ms" on stderr (Main). Like the the old app loop it asks for a frame after every frame, so an idle
/// window keeps drawing and a gap always means the app was busy, not that nothing changed.
class JankLog : public QObject {
    Q_OBJECT

public:
    /// A frame gap longer than this is a stutter (40 ms: more than two frames at 60 Hz).
    static constexpr qint64 THRESHOLD_MS = 40;

    /// `report` gets each stutter's length; by default it is printed.
    explicit JankLog(QQuickWindow& window, std::function<void(qint64 ms)> report = {});

    /// Starts a log on `window` when APOLLO_JANK is set; the window owns it.
    static void fromEnvironment(QQuickWindow& window);

    /// Feeds one frame's time; public so the threshold can be tested without a window.
    void frame(qint64 nowMs);

private:
    std::function<void(qint64)> report_;
    qint64 last_ = -1;
};

}  // namespace apollo::ui
