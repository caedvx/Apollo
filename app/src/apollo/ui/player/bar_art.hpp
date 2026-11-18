// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include "apollo/model/models.hpp"

namespace apollo::ui {
class Tween;
struct UiContext;
namespace cd {
class Disc;
class DiscSpin;
class JewelCase;
}  // namespace cd
}  // namespace apollo::ui

namespace apollo::ui::player {

/// The player bar's art, 76×54 (Player PlayerBar): a mini jewel case with its disc peeking out to the right,
/// spinning while it plays and easing to a stop when paused. They are Now Playing's case and disc ("np-case",
/// "np-disc"), so opening it grows them out of the bar and closing it shrinks them back (SharedElements). Fades out
/// while Now Playing shows them big.
class BarArt : public QQuickItem {
    Q_OBJECT
public:
    static constexpr double WIDTH = 76;
    static constexpr double HEIGHT = 54;

    explicit BarArt(UiContext& ui, QQuickItem* parent = nullptr);
    void setSong(const Song* song);
    void setPlaying(bool playing);
    void setShown(bool shown, bool animate);

    cd::JewelCase* jewelCase() const { return case_; }
    cd::Disc* disc() const { return disc_; }

private:
    cd::DiscSpin* spin_;
    cd::Disc* disc_;
    cd::JewelCase* case_;
    Tween* fade_;
};

}  // namespace apollo::ui::player
