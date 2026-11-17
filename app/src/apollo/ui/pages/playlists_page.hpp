// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointer>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class CollectionHeader;
class PageNote;
class Tween;
class VirtualGrid;

/// Every playlist as a card in a grid (CollectionPages PlaylistsScreen), under a glass header saying how many.
/// A card opens its playlist; right click plays, shuffles or queues it.
class PlaylistsPage : public Page {
    Q_OBJECT

public:
    PlaylistsPage(PageEnv& env, QQuickItem* parent = nullptr);

    bool pageKey(int key) override;

    // For tests.
    const std::vector<Playlist>& playlists() const { return playlists_; }
    VirtualGrid* grid() const { return grid_; }
    QString note() const;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void load();
    void show(std::vector<Playlist> playlists);
    void place();

    PageEnv& env_;
    std::vector<Playlist> playlists_;
    QPointer<CollectionHeader> header_;
    bool ownHeader_ = false;
    VirtualGrid* grid_;
    PageNote* note_;
    Tween* reveal_ = nullptr;
};

}  // namespace apollo::ui
