// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QString>

namespace apollo::ui {

struct UiContext;

/// The playing cover, scaled up and heavily blurred under a black dim, filling the item; crossfades (900 ms) when
/// the cover changes; nothing (black) when there is none. Port of common/Ambient AmbientCover.
class AmbientCover : public QQuickItem {
    Q_OBJECT
public:
    AmbientCover(UiContext& ui, double dim, double blur, QQuickItem* parent = nullptr);
    void setCover(const QString& coverArt);
};

}  // namespace apollo::ui
