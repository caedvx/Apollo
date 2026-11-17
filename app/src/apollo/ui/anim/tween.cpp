// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/anim/tween.hpp"

#include <QSignalBlocker>
#include <QTimer>

#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

Tween::Tween(double initial, std::function<void(double)> apply, QObject* parent)
    : QObject(parent), apply_(std::move(apply)), value_(initial), target_(initial) {
    animation_.setEasingCurve(motion::expoOut());
    connect(&animation_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        value_ = v.toDouble();
        apply_(value_);
    });
}

void Tween::to(double target, int durationMs, int delayMs) {
    target_ = target;
    const int token = ++delayToken_;
    auto start = [this, target, durationMs, token] {
        if (token != delayToken_) return;
        animation_.stop();
        if (durationMs <= 0 || value_ == target) {
            jump(target);
            return;
        }
        {
            // A finished animation reports its new end value as soon as it is set; nothing may be applied before
            // start() reports the true first frame.
            QSignalBlocker quiet(&animation_);
            animation_.setStartValue(value_);
            animation_.setEndValue(target);
            animation_.setDuration(motion::ms(durationMs));
        }
        animation_.start();
    };
    if (delayMs > 0) QTimer::singleShot(motion::ms(delayMs), this, start);
    else start();
}

void Tween::jump(double value) {
    ++delayToken_;
    animation_.stop();
    value_ = value;
    target_ = value;
    apply_(value_);
}

}  // namespace apollo::ui
