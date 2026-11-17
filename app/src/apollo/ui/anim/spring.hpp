// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QAbstractAnimation>
#include <functional>

namespace apollo::ui {

/// the old UI toolkit-style spring parameters: damping ratio (1 = no overshoot) and stiffness (unit mass).
struct SpringSpec {
    double dampingRatio;
    double stiffness;
};

namespace springs {
/// Interruptible settle for anything the user can redirect mid-motion; lands like expo-out, no bounce.
inline constexpr SpringSpec SETTLE{1.0, 380};
SpringSpec selection(bool liquid);
SpringSpec press(bool liquid);
/// The selection drop's leading and trailing edges (see LiquidSelector).
SpringSpec lead(bool liquid, bool frosted);
SpringSpec trail(bool liquid, bool frosted);
}  // namespace springs

/// A number that springs toward its target, keeping its velocity when retargeted. Runs on Qt's animation clock
/// (vsync), calling `apply` every frame until it settles. APOLLO_SLOWMO slows it like the old UI toolkit's slowMotion.
class Spring : public QAbstractAnimation {
    Q_OBJECT

public:
    Spring(double initial, SpringSpec spec, std::function<void(double)> apply, QObject* parent);

    void setSpec(SpringSpec spec) { spec_ = spec; }
    void to(double target);
    void jump(double value);
    double value() const { return value_; }
    double target() const { return target_; }
    int duration() const override { return -1; }

protected:
    void updateCurrentTime(int ms) override;

private:
    SpringSpec spec_;
    std::function<void(double)> apply_;
    double value_;
    double velocity_ = 0;
    double target_;
    int lastMs_ = 0;
};

}  // namespace apollo::ui
