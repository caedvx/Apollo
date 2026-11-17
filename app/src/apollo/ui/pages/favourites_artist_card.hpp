// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "apollo/model/models.hpp"
#include "apollo/ui/library/widgets.hpp"

namespace apollo::ui {

struct UiContext;
class RoundedRect;
class Text;

/// An artist on the Favourites page (BrowsePages DiscCard, drawn flat): a card with the artist's picture as a
/// round disc, the name and "N albums" centred under it. clicked() opens the artist; right click asks for its menu.
class FavouriteArtistCard : public ContextPressable {
    Q_OBJECT

public:
    explicit FavouriteArtistCard(UiContext& ui, QQuickItem* parent = nullptr);

    void setArtist(const Artist& artist);
    const Artist& artist() const { return artist_; }

    /// Height of a card `width` wide, for VirtualGrid::setTileHeight.
    static double heightFor(double width);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    Artist artist_;
    RoundedRect* card_;
    CoverImage* disc_;
    RoundedRect* hole_;
    Text* name_;
    Text* detail_;
};

}  // namespace apollo::ui
