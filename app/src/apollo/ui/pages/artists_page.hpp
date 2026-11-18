// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QChar>
#include <QPointer>
#include <QString>
#include <functional>
#include <map>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
struct UiContext;
class Glass;
class HoverBackground;
class Text;
class Tween;
class VirtualGrid;

namespace cd {
class Disc;
}

/// The letter an artist files under: A to Z, everything else under '#'. A leading "The " doesn't count, as on a
/// record shop rack (BrowsePages Artist.letter).
QChar artistLetter(const QString& name);

/// Where each letter starts in a list sorted for the rack: the first index filed under it.
std::map<QChar, int> artistLetterStarts(const std::vector<Artist>& artists);

/// "1 album", "12 albums".
QString artistAlbumCount(int count);

/// An artist's disc standing on its own piece of glass (BrowsePages DiscCard): a still CD printed with the
/// artist's picture and name, the name and how many albums under it. clicked() opens the artist; right click asks
/// for the menu.
class ArtistCard : public ContextPressable {
    Q_OBJECT

public:
    explicit ArtistCard(UiContext& ui, QQuickItem* parent = nullptr);

    void setArtist(const Artist& artist);
    const Artist& artist() const { return artist_; }
    cd::Disc* disc() const { return disc_; }

    /// Height of a card `width` wide, for VirtualGrid::setTileHeight.
    static double heightFor(double width);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    Artist artist_;
    Glass* glass_;
    HoverBackground* hover_;
    cd::Disc* disc_;
    Text* name_;
    Text* albums_;
};

/// The Artists page's glass header: the title, the count, and "#" plus A to Z to jump with. Letters nobody files
/// under are faint and do nothing. Set its width; its implicit height follows the content.
class ArtistsHeader : public QQuickItem {
public:
    explicit ArtistsHeader(QQuickItem* parent = nullptr);

    void setCount(int artists);
    /// Lights the letters someone files under.
    void setLetters(const std::map<QChar, int>& starts);
    /// Called with the letter clicked.
    std::function<void(QChar)> onLetter;

    /// The button for `letter` ('#', 'A' to 'Z'), for tests and the debug driver.
    Pressable* letterButton(QChar letter) const;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();

    Text* title_;
    Text* count_;
    std::vector<std::pair<QChar, Pressable*>> letters_;
};

/// Every artist in the library as a wall of discs, A to Z with aliases merged (BrowsePages ArtistsScreen). The
/// title, the count and an A–Z row to jump with sit in the shell's glass header.
class ArtistsPage : public Page {
    Q_OBJECT

public:
    ArtistsPage(PageEnv& env, QQuickItem* parent = nullptr);

    /// What is on screen: loading, the error message, or the artists (tests).
    bool loading() const { return loading_; }
    const QString& error() const { return error_; }
    const std::vector<Artist>& artists() const { return artists_; }
    VirtualGrid* grid() const { return grid_; }
    ArtistsHeader* header() const { return header_; }
    /// Scrolls so the first artist under `letter` is at the top; false when none is.
    bool jumpTo(QChar letter);

    bool pageKey(int key) override;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void load();
    void show(const std::vector<Artist>& artists);
    void fail(const QString& message);
    void place();
    void openMenu(ArtistCard* card, QPointF scenePos);

    PageEnv& env_;
    std::vector<Artist> artists_;
    std::map<QChar, int> starts_;
    bool loading_ = true;
    QString error_;
    /// Lent to the shell's glass header when there is a shell (it may delete it first), else the grid's header.
    QPointer<ArtistsHeader> header_;
    VirtualGrid* grid_;
    Text* message_;
    Tween* reveal_;
};

}  // namespace apollo::ui
