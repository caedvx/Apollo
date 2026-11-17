// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QVariantAnimation>
#include <functional>

namespace apollo::ui {

/// One number moving to a target along the house curve (expo-out), calling `apply` every frame. Retargeting mid-way
/// starts from where the number is now, so motion never jumps. Durations go through motion::ms (APOLLO_SLOWMO).
class Tween : public QObject {
    Q_OBJECT

public:
    Tween(double initial, std::function<void(double)> apply, QObject* parent);

    void to(double target, int durationMs, int delayMs = 0);
    /// Sets the value at once, stopping any motion.
    void jump(double value);
    double value() const { return value_; }
    double target() const { return target_; }

private:
    QVariantAnimation animation_;
    std::function<void(double)> apply_;
    double value_;
    double target_;
    int delayToken_ = 0;
};

}  // namespace apollo::ui
