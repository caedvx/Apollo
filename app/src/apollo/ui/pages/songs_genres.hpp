// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QString>
#include <vector>

#include "apollo/model/models.hpp"

namespace apollo::ui {

class Pressable;

/// The Songs header's genre filter (SongsPage GenreChips, Library Chip): "All", then a pill per genre with its
/// song count, 8 px apart in one row that scrolls sideways when it is wider than the header. The chosen pill is
/// filled white. An empty genre name means All. Set its width; its height is the pills'.
class GenreChips : public QQuickItem {
    Q_OBJECT

public:
    GenreChips(const std::vector<Genre>& genres, const QString& selected, QQuickItem* parent = nullptr);

    void setSelected(const QString& genre);
    /// The pill for `genre`, "" for All (tests).
    Pressable* chip(const QString& genre) const;
    /// How far the row is scrolled sideways.
    double offset() const { return offset_; }
    void scrollTo(double offset);

signals:
    void picked(const QString& genre);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    class Chip;

    QQuickItem* row_;
    std::vector<Chip*> chips_;
    double rowWidth_ = 0;
    double offset_ = 0;
};

}  // namespace apollo::ui
