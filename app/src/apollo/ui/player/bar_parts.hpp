// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <array>

#include "apollo/ui/scene/pressable.hpp"

namespace apollo::ui {
class Icon;
class RoundedRect;
class Tween;
}  // namespace apollo::ui

namespace apollo::ui::player {

/// A clickable area whose background lights to white 6 % on hover (Controls hoverBackground), 10 px radius.
class HoverArea : public Pressable {
    Q_OBJECT
public:
    explicit HoverArea(QQuickItem* parent = nullptr);

private:
    RoundedRect* background_;
    Tween* glow_;
};

/// The round "Mix this": a white 38 px disc with a black shuffle icon (player/Player MixThisButton, compact).
class MixOrb : public Pressable {
    Q_OBJECT
public:
    static constexpr double SIZE = 38;
    explicit MixOrb(QQuickItem* parent = nullptr);
};

/// Five 14 px stars; hovering previews a rating, clicking the current one again clears it
/// (common/LibraryWidgets RatingStars).
class RatingStars : public QQuickItem {
    Q_OBJECT
public:
    static constexpr double STAR = 14;
    explicit RatingStars(QQuickItem* parent = nullptr);
    void setRating(int rating);
    int rating() const { return rating_; }

signals:
    void rated(int stars);

private:
    void paint();

    std::array<Pressable*, 5> stars_{};
    std::array<Icon*, 5> icons_{};
    int rating_ = 0;
    int hoverAt_ = 0;
};

}  // namespace apollo::ui::player
