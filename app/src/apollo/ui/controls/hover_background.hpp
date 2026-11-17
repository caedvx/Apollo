// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "apollo/ui/scene/rounded_rect.hpp"

namespace apollo::ui {

class Pressable;
class Tween;

/// Port of Controls hoverBackground: a soft rounded fill behind a Pressable's content that fades in while the
/// pointer is over it. Fills its parent and stays underneath the parent's other children.
class HoverBackground : public RoundedRect {
    Q_OBJECT

public:
    explicit HoverBackground(Pressable* target, double radius = 8, const QColor& color = QColor::fromRgbF(1, 1, 1, 0.06f));

private:
    void fit();

    QColor color_;
    Tween* fade_;
};

}  // namespace apollo::ui
