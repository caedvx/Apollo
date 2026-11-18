// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QString>
#include <QTimer>
#include <memory>

#include "apollo/ui/context.hpp"
#include "apollo/ui/shell/dest.hpp"
#include "apollo/ui/shell/page_stack.hpp"
#include "apollo/ui/shell/pages.hpp"
#include "apollo/ui/shell/shell_layout.hpp"

namespace apollo::services {
class PlayerActions;
}

namespace apollo::ui {

class AmbientCover;
class Backdrop;
class CoverLoader;
class VerticalGradient;
class Glass;
class GlassPrefs;
class LibraryData;
class NowPlaying;
class PageSlot;
class PlayerBar;
class Pressable;
class QueuePanel;
class Rail;
class RoundedRect;
class SharedElements;
class Text;
class TopNav;
class Tween;
enum class NowPlayingLayout;
namespace cd {
class CaseFlight;
}
namespace lyrics {
class LyricsFeed;
}

/// The whole logged-in window (port of AppShell): the ambient cover glowing on black, the page for the current
/// destination over it, and the floating glass chrome on top (top nav or side rail, the page's glass header, the
/// queue drawer, notices, the player bar). Owns the navigation stack, the Now Playing / lyrics modes and the
/// keyboard shortcuts. Fills its parent.
///
/// Layers, bottom to top: ground → AmbientCover (what glass on the pages bends: UiContext::ambient) → pages and the
/// scroll-edge fades (with the art, what the chrome bends: UiContext::chrome) → chrome.
class AppShell : public QQuickItem {
    Q_OBJECT

public:
    AppShell(GlassPrefs& glass, CoverLoader& covers, services::PlayerActions& player, ShellLayout layout,
             QQuickItem* parent = nullptr);
    ~AppShell() override;

    UiContext& ui() { return *ui_; }

    ShellLayout shellLayout() const { return layout_; }
    void setShellLayout(ShellLayout layout);
    /// Who builds the pages; the page on screen is rebuilt. Defaults to placeholderPages().
    void setPageFactory(PageFactory factory);

    // Navigation (AppShell open/root/back). Every change fades through to the new page.
    const PageStack& stack() const { return stack_; }
    /// Opens a page on top of the current one (album, artist, playlist).
    void open(const Dest& dest);
    /// Switches to a rail destination, dropping the pages opened from the old one.
    void root(const Dest& dest);
    /// False when already at the root.
    bool back();

    // Now Playing replaces the pages; with lyrics expanded the player bar comes back as its transport.
    bool nowPlaying() const { return nowPlaying_; }
    bool showingLyrics() const { return showLyrics_; }
    bool lyricsExpanded() const { return lyricsExpanded_; }
    void setNowPlaying(bool on);
    void setLyrics(bool show, bool expanded);
    /// Now Playing's layout (config `nowPlaying`) and where its lyrics come from (null: none).
    void setNowPlayingLayout(NowPlayingLayout layout);
    void setLyricsFeed(lyrics::LyricsFeed* feed);
    NowPlaying* nowPlayingView() const { return nowPlayingView_; }
    /// The window fills the screen (WindowFill): Now Playing's side panel takes a share of it.
    void setWindowFilled(bool filled);

    /// The case flying between the Home shelf and an album page (AppShell's CaseFlight), over the pages and
    /// under the chrome. A rail switch cancels it; going back from an album to Home flies the case home.
    cd::CaseFlight* flight() const { return flight_; }
    /// What carries across when opening a page, going back, and opening or closing Now Playing (Shared):
    /// artist discs, album cases, the player bar's case and disc. Above everything, chrome included.
    SharedElements* shared() const { return shared_; }

    bool queueOpen() const { return queueOpen_; }
    void setQueueOpen(bool open);

    /// A short message in a glass pill above the player bar for three seconds.
    void showNotice(const QString& text);
    QString notice() const;

    /// Room the floating chrome takes at the window edges.
    ChromeInsets insets() const { return chromeInsets(layout_); }
    /// The top bar plus the page's glass header: where scrolling content starts.
    double chromeTop() const;
    bool compact() const { return isCompact(width()); }

    /// A page hands its header to the shell, which draws it on dense glass below the top bar (PageChrome): drawn
    /// inside the page it would have to bend itself. The shell owns `content` from here on and deletes it when it is
    /// replaced or released. Only the latest owner can release; an owner's destruction releases it.
    void claimHeader(QObject* owner, QQuickItem* content);
    void releaseHeader(QObject* owner);
    /// Puts a page's own album art behind the app while it is shown, instead of the playing song's (Backdrop).
    void claimBackdrop(QObject* owner, const QString& coverArt);
    void releaseBackdrop(QObject* owner);

    /// Where the player bar's heart and stars read what was set this session (null: only what they set themselves).
    void setLibrary(LibraryData* library);

signals:
    /// The page on screen changed (after open, root or back).
    void pageChanged(const Dest& dest);
    void chromeTopChanged();
    /// From the player bar's heart and stars, for the current song; the shell's owner talks to the server.
    void starToggled(bool starred);
    void rated(int stars);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    bool childMouseEventFilter(QQuickItem* item, QEvent* event) override;

private:
    void buildNav();
    void showCurrent();
    void applyModes();
    void updateAmbient();
    void mouseBack();
    void takeFocus();

    GlassPrefs& glass_;
    services::PlayerActions& player_;
    ShellLayout layout_;
    PageFactory pages_ = placeholderPages();

    QQuickItem* scene_;
    QQuickItem* ambientLayer_;
    QQuickItem* chrome_;
    std::unique_ptr<Backdrop> chromeBackdrop_;
    std::unique_ptr<Backdrop> ambientBackdrop_;
    std::unique_ptr<UiContext> ui_;

    RoundedRect* ground_;
    AmbientCover* ambient_;
    QQuickItem* library_;
    PageSlot* current_ = nullptr;
    cd::CaseFlight* flight_;
    QQuickItem* nowPlayingLayer_;
    NowPlaying* nowPlayingView_;
    VerticalGradient* topFade_;
    VerticalGradient* bottomFade_;

    Glass* headerGlass_;
    QPointer<QQuickItem> header_;
    QObject* headerOwner_ = nullptr;
    QQuickItem* nav_ = nullptr;
    RoundedRect* scrim_;
    Pressable* scrimHit_;
    Glass* queueGlass_;
    QueuePanel* queuePanel_;
    Glass* noticeGlass_;
    Text* noticeText_;
    Glass* barGlass_;
    PlayerBar* playerBar_;
    SharedElements* shared_;

    Tween* libraryFade_;
    Tween* nowPlayingFade_;
    Tween* barAway_;
    Tween* queueShown_;
    Tween* noticeShown_;
    QTimer noticeTimer_;

    PageStack stack_;
    bool nowPlaying_ = false;
    /// Now Playing as last applied: whether its case and disc have already been carried over.
    bool nowPlayingShown_ = false;
    bool showLyrics_ = false;
    bool lyricsExpanded_ = false;
    bool queueOpen_ = false;
    QObject* backdropOwner_ = nullptr;
    QString backdropOverride_;
    QString shownCover_;
    QMetaObject::Connection focusWatch_;
};

}  // namespace apollo::ui
