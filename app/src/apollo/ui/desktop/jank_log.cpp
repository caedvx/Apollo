// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/desktop/jank_log.hpp"

#include <QQuickWindow>
#include <cstdio>
#include <memory>
#include <utility>

namespace apollo::ui {

JankLog::JankLog(QQuickWindow& window, std::function<void(qint64)> report)
    : QObject(&window), report_(std::move(report)) {
    if (!report_) report_ = [](qint64 ms) { std::fprintf(stderr, "JANK %lldms\n", static_cast<long long>(ms)); };
    // afterAnimating runs on the UI thread once per frame, like the old UI toolkit's withFrameNanos.
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    QQuickWindow* target = &window;
    connect(&window, &QQuickWindow::afterAnimating, this, [this, clock, target] {
        frame(clock->elapsed());
        target->update();
    });
    window.update();
}

void JankLog::fromEnvironment(QQuickWindow& window) {
    if (qEnvironmentVariableIsSet("APOLLO_JANK")) new JankLog(window);
}

void JankLog::frame(qint64 nowMs) {
    if (last_ >= 0 && nowMs - last_ > THRESHOLD_MS) report_(nowMs - last_);
    last_ = nowMs;
}

}  // namespace apollo::ui
