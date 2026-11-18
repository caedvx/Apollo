// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QRectF>
#include <QString>

#include "apollo/model/models.hpp"

namespace apollo::ui {

struct UiContext;

namespace cd {
class Disc;
class DiscSpin;
class JewelCase;
}  // namespace cd

namespace player {

/// Where the shut case and its disc go in a box of `size`, the pair centred (Player CaseAndDisc).
struct CaseAndDiscBoxes {
    QRectF jewelCase;
    QRectF disc;
};
CaseAndDiscBoxes caseAndDiscLayout(QSizeF size);

/// What Now Playing swaps the case on: the album, or the song when it has none. A new track on the same album
/// keeps the case where it is.
QString caseKey(const Song* song);

/// The shut case turned 14° with its disc slid out from behind it to the right, spinning while it plays (port of
/// Player CaseAndDisc). Fills its box; with no song only the bare disc shows.
///
///     auto* art = new player::CaseAndDisc(ui, state.playing, slot);
///     art->setSong(state.current());
///     art->setPlaying(state.playing);
class CaseAndDisc : public QQuickItem {
    Q_OBJECT

public:
    static constexpr double YAW = 14;

    /// `playing`: a disc first shown mid-song is already at full speed.
    CaseAndDisc(UiContext& ui, bool playing, QQuickItem* parent = nullptr);

    void setSong(const Song* song);
    void setPlaying(bool playing);

    cd::JewelCase* jewelCase() const { return case_; }
    cd::Disc* disc() const { return disc_; }
    cd::DiscSpin* spin() const { return spin_; }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    cd::DiscSpin* spin_;
    cd::Disc* disc_;
    cd::JewelCase* case_;
};

}  // namespace player
}  // namespace apollo::ui
