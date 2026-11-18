// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointer>
#include <optional>
#include <string>

#include "apollo/model/models.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class CollectionHeader;
class PageNote;
class PillButton;
class Segmented;
class Tween;
class VirtualGrid;
class VirtualView;

/// Everything starred (CollectionPages FavouritesScreen): Songs, Albums and Artists tabs in the glass header.
/// Songs are glass tiles; one plays the favourite songs from there, and Play all and Shuffle sit beside the tabs on
/// Songs. Albums are jewel cases that open or play; artists are discs on glass that open.
class FavouritesPage : public Page {
    Q_OBJECT

public:
    enum class Tab { Songs, Albums, Artists };

    FavouritesPage(PageEnv& env, QQuickItem* parent = nullptr);

    void setTab(Tab tab);
    Tab tab() const { return tab_; }
    bool pageKey(int key) override;

    // For tests.
    const std::optional<Starred>& starred() const { return starred_; }
    VirtualGrid* songs() const { return songs_; }
    VirtualGrid* albums() const { return albums_; }
    VirtualGrid* artists() const { return artists_; }
    PillButton* playAllButton() const { return playAll_; }
    PillButton* shuffleButton() const { return shuffle_; }
    QString note() const;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void load();
    void show(const Starred& starred);
    void playingChanged();
    void refreshHeader();
    VirtualView* current() const;
    void place();

    PageEnv& env_;
    std::optional<Starred> starred_;
    Tab tab_ = Tab::Songs;
    std::string playing_;

    QPointer<CollectionHeader> header_;
    bool ownHeader_ = false;
    Segmented* tabs_;
    PillButton* playAll_;
    PillButton* shuffle_;
    QQuickItem* content_;
    VirtualGrid* songs_;
    VirtualGrid* albums_;
    VirtualGrid* artists_;
    PageNote* note_;
    Tween* reveal_ = nullptr;
};

}  // namespace apollo::ui
