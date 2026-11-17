// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/anim/spring.hpp"

#include <cmath>

#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

SpringSpec springs::selection(bool liquid) { return {liquid ? 0.75 : 1.0, 420}; }
SpringSpec springs::press(bool liquid) { return {liquid ? 0.6 : 1.0, 700}; }
SpringSpec springs::lead(bool liquid, bool frosted) { return {liquid ? 0.75 : 1.0, frosted ? 420.0 : 900.0}; }
SpringSpec springs::trail(bool liquid, bool frosted) { return {liquid ? 0.8 : 1.0, frosted ? 420.0 : 260.0}; }

Spring::Spring(double initial, SpringSpec spec, std::function<void(double)> apply, QObject* parent)
    : QAbstractAnimation(parent), spec_(spec), apply_(std::move(apply)), value_(initial), target_(initial) {}

void Spring::to(double target) {
    target_ = target;
    if (state() != Running) {
        lastMs_ = 0;
        start();
    }
}

void Spring::jump(double value) {
    stop();
    value_ = value;
    target_ = value;
    velocity_ = 0;
    apply_(value_);
}

void Spring::updateCurrentTime(int ms) {
    // Slow motion stretches time the way the old UI toolkit divides stiffness by slowMotion².
    const double slow = motion::ms(1000) / 1000.0;
    double dt = (ms - lastMs_) / 1000.0 / slow;
    lastMs_ = ms;
    const double k = spec_.stiffness;
    const double c = 2 * spec_.dampingRatio * std::sqrt(k);
    // Small fixed steps keep the integration stable however long a frame took.
    while (dt > 0) {
        const double h = std::min(dt, 0.004);
        const double force = -k * (value_ - target_) - c * velocity_;
        velocity_ += force * h;
        value_ += velocity_ * h;
        dt -= h;
    }
    if (std::abs(value_ - target_) < 0.001 && std::abs(velocity_) < 0.01) {
        value_ = target_;
        velocity_ = 0;
        apply_(value_);
        stop();
        return;
    }
    apply_(value_);
}

}  // namespace apollo::ui
