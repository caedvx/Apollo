// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/app_shell.hpp"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <algorithm>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/ambient/ambient_cover.hpp"
#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/case_flight.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/player/now_playing.hpp"
#include "apollo/ui/player/player_bar.hpp"
#include "apollo/ui/player/queue_panel.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/ambient/vertical_gradient.hpp"
#include "apollo/ui/shell/nav.hpp"
#include "apollo/ui/shell/shared_elements.hpp"
#include "apollo/ui/shell/shortcuts.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

using namespace shell_metrics;

namespace {
constexpr double AMBIENT_DIM = 0.46;
constexpr double AMBIENT_BLUR = 56;
constexpr double SCRIM_ALPHA = 0.35;
constexpr double BACK_PADDING = 10;
constexpr double NOTICE_PAD_X = 18;
constexpr double NOTICE_PAD_Y = 9;

/// Fade-through: the old screen goes quickly, the new one arrives just after, so the two never ghost together.
void fadeThrough(Tween* fade, bool in) {
    if (in) fade->to(1, motion::FADE_IN_AFTER, motion::FADE_IN_DELAY);
    else fade->to(0, motion::FADE_OUT_FAST);
}
}  // namespace

/// One destination on screen: its page and, above the root, a back button. Fades in after the old one has faded
/// out; rail switches also drift it in from 48 px above or below. Deletes itself once faded out.
class PageSlot : public QQuickItem {
public:
    PageSlot(const Dest& dest, std::function<void()> relayout, QQuickItem* parent) : QQuickItem(parent), dest(dest) {
        setOpacity(0);
        fade = new Tween(0, [this](double v) {
            setOpacity(v);
            if (leaving && v <= 0) deleteLater();
        }, this);
        drift = new Spring(0, springs::SETTLE, [relayout = std::move(relayout)](double) { relayout(); }, this);
    }
    void leave() {
        leaving = true;
        setEnabled(false);
        fadeThrough(fade, false);
    }

    Dest dest;
    Page* page = nullptr;
    IconButton* backButton = nullptr;
    Tween* fade;
    Spring* drift;
    bool leaving = false;
};

AppShell::AppShell(GlassPrefs& glass, CoverLoader& covers, services::PlayerActions& player, ShellLayout layout,
                   QQuickItem* parent)
    : QQuickItem(parent), glass_(glass), player_(player), layout_(layout) {
    setFlag(ItemIsFocusScope);
    setAcceptedMouseButtons(Qt::BackButton);
    setFiltersChildMouseEvents(true);

    scene_ = new QQuickItem(this);
    ambientLayer_ = new QQuickItem(scene_);
    chrome_ = new QQuickItem(this);
    chromeBackdrop_ = std::make_unique<Backdrop>(scene_, this);
    ambientBackdrop_ = std::make_unique<Backdrop>(ambientLayer_, this);
    ui_ = std::make_unique<UiContext>(UiContext{glass, covers, *chromeBackdrop_, *ambientBackdrop_});

    ground_ = new RoundedRect(ambientLayer_);
    ground_->setColor(colors::Bg);
    ambient_ = new AmbientCover(*ui_, AMBIENT_DIM, AMBIENT_BLUR, ambientLayer_);

    library_ = new QQuickItem(scene_);
    flight_ = new cd::CaseFlight(*ui_, scene_);
    nowPlayingLayer_ = new QQuickItem(scene_);
    nowPlayingLayer_->setVisible(false);
    nowPlayingLayer_->setOpacity(0);
    nowPlayingView_ = new NowPlaying(*ui_, player, nowPlayingLayer_);

    // Scroll edges: content running under the top bar and the player fades into the ground, so what the glass
    // bends there is colour, not half-cut lines of text.
    topFade_ = new VerticalGradient(QGradientStops{{0, QColor::fromRgbF(0, 0, 0, 0.78f)}, {0.7, QColor::fromRgbF(0, 0, 0, 0.45f)},
                             {1, QColor::fromRgbF(0, 0, 0, 0)}},
                            scene_);
    bottomFade_ = new VerticalGradient(QGradientStops{{0, QColor::fromRgbF(0, 0, 0, 0)}, {1, QColor::fromRgbF(0, 0, 0, 0.7f)}}, scene_);

    headerGlass_ = new Glass(*chromeBackdrop_, glass, GlassKind::DensePanel, HEADER_RADIUS, chrome_);
    headerGlass_->setZ(1);
    headerGlass_->setVisible(false);

    scrim_ = new RoundedRect(chrome_);
    scrim_->setColor(QColor::fromRgbF(0, 0, 0, static_cast<float>(SCRIM_ALPHA)));
    scrim_->setZ(3);
    scrim_->setVisible(false);
    scrimHit_ = new Pressable(scrim_);
    scrimHit_->setCursor(Qt::ArrowCursor);
    connect(scrimHit_, &Pressable::clicked, this, [this] { setQueueOpen(false); });

    queueGlass_ = new Glass(*chromeBackdrop_, glass, GlassKind::DensePanel, QUEUE_RADIUS, chrome_);
    queueGlass_->setZ(4);
    queueGlass_->setVisible(false);
    queuePanel_ = new QueuePanel(*ui_, player, true, queueGlass_);

    noticeGlass_ = new Glass(*chromeBackdrop_, glass, GlassKind::Panel, 0, chrome_);
    noticeGlass_->setPill(true);
    noticeGlass_->setZ(5);
    noticeGlass_->setVisible(false);
    noticeText_ = new Text(QString(), type::body(), colors::OnBg, noticeGlass_);
    noticeText_->setPosition(QPointF(NOTICE_PAD_X, NOTICE_PAD_Y));
    connect(noticeText_, &QQuickItem::implicitWidthChanged, this, &QQuickItem::polish);

    barGlass_ = new Glass(*chromeBackdrop_, glass, GlassKind::Panel, BAR_RADIUS, chrome_);
    barGlass_->setZ(6);
    playerBar_ = new PlayerBar(*ui_, player, barGlass_);
    // Created last, so flying elements draw over the chrome too.
    shared_ = new SharedElements(glass, this);

    auto relayout = [this](double) { polish(); };
    libraryFade_ = new Tween(1, [this](double v) {
        library_->setOpacity(v);
        library_->setVisible(v > 0);
    }, this);
    nowPlayingFade_ = new Tween(0, [this](double v) {
        nowPlayingLayer_->setOpacity(v);
        // Shown (if still transparent) from the moment it is asked for, so its case and disc can be found to fly to.
        nowPlayingLayer_->setVisible(v > 0 || nowPlaying_);
        nowPlayingView_->setFading(v > 0 && v < 1);
    }, this);
    barAway_ = new Tween(0, relayout, this);
    queueShown_ = new Tween(0, relayout, this);
    noticeShown_ = new Tween(0, relayout, this);
    noticeTimer_.setSingleShot(true);
    connect(&noticeTimer_, &QTimer::timeout, this, [this] { noticeShown_->to(0, motion::QUICK); });

    connect(playerBar_, &PlayerBar::toggleQueue, this, [this] { setQueueOpen(!queueOpen_); });
    connect(playerBar_, &PlayerBar::openNowPlaying, this, [this] {
        showLyrics_ = false;
        if (!nowPlaying_) lyricsExpanded_ = false;
        nowPlaying_ = !nowPlaying_;
        applyModes();
        takeFocus();
    });
    connect(playerBar_, &PlayerBar::openLyrics, this, [this] {
        if (!nowPlaying_) lyricsExpanded_ = false;
        showLyrics_ = true;
        nowPlaying_ = true;
        applyModes();
        takeFocus();
    });
    connect(playerBar_, &PlayerBar::starToggled, this, &AppShell::starToggled);
    connect(playerBar_, &PlayerBar::rated, this, &AppShell::rated);
    connect(nowPlayingView_, &NowPlaying::closeRequested, this, [this] {
        setNowPlaying(false);
        takeFocus();
    });
    connect(nowPlayingView_, &NowPlaying::lyricsRequested, this, [this](bool show) {
        setLyrics(show, show && lyricsExpanded_);
        takeFocus();
    });
    connect(nowPlayingView_, &NowPlaying::lyricsExpandRequested, this, [this](bool expanded) {
        setLyrics(showLyrics_, expanded);
        takeFocus();
    });
    connect(nowPlayingView_, &NowPlaying::starToggled, this, &AppShell::starToggled);
    connect(nowPlayingView_, &NowPlaying::rated, this, &AppShell::rated);
    connect(&player_, &services::PlayerActions::stateChanged, this, &AppShell::updateAmbient);
    connect(&player_, &services::PlayerActions::notice, this, &AppShell::showNotice);

    if (parent) {
        auto fill = [this] { setSize(parentItem()->size()); };
        connect(parent, &QQuickItem::widthChanged, this, fill);
        connect(parent, &QQuickItem::heightChanged, this, fill);
        fill();
    }

    buildNav();
    showCurrent();
    applyModes();
    updateAmbient();
}

AppShell::~AppShell() { disconnect(focusWatch_); }

void AppShell::buildNav() {
    delete nav_;
    if (layout_ == ShellLayout::TopBar) {
        auto* nav = new TopNav(*ui_, chrome_);
        connect(nav, &TopNav::selected, this, [this](Dest::Kind kind) { root(Dest{kind, {}}); });
        nav->setSelected(stack_.root().kind);
        nav->setLabels(!compact());
        nav_ = nav;
    } else {
        auto* rail = new Rail(*ui_, chrome_);
        connect(rail, &Rail::selected, this, [this](Dest::Kind kind) { root(Dest{kind, {}}); });
        rail->setSelected(stack_.root().kind);
        nav_ = rail;
    }
    nav_->setZ(2);
    connect(nav_, &QQuickItem::implicitWidthChanged, this, &QQuickItem::polish);
    connect(nav_, &QQuickItem::implicitHeightChanged, this, &QQuickItem::polish);
    connect(nav_, &QQuickItem::widthChanged, this, &QQuickItem::polish);
    connect(nav_, &QQuickItem::heightChanged, this, &QQuickItem::polish);
}

void AppShell::setShellLayout(ShellLayout layout) {
    if (layout == layout_) return;
    layout_ = layout;
    buildNav();
    emit chromeTopChanged();
    polish();
}

void AppShell::setPageFactory(PageFactory factory) {
    pages_ = std::move(factory);
    if (current_) {
        current_->leave();
        current_ = nullptr;
    }
    showCurrent();
}

void AppShell::open(const Dest& dest) {
    stack_.open(dest);
    showCurrent();
}

void AppShell::root(const Dest& dest) {
    // Asked for the page already showing: no new page, but it may want the keyboard again (Search's field).
    const bool again = current_ && current_->dest == dest && current_->page;
    stack_.reset(dest);
    flight_->cancel();
    shared_->cancel();
    showCurrent();
    if (again && current_ && current_->dest == dest && current_->page) current_->page->focusPrimary();
}

void AppShell::setLibrary(LibraryData* library) { playerBar_->setLibrary(library); }

bool AppShell::back() {
    const Dest leaving = stack_.current();
    if (!stack_.back()) return false;
    const bool home = leaving.kind == Dest::Kind::Album && stack_.current().kind == Dest::Kind::Home;
    flight_->returnFrom(home ? leaving.id : QString());
    showCurrent();
    return true;
}

void AppShell::showCurrent() {
    const Dest& dest = stack_.current();
    if (auto* nav = qobject_cast<TopNav*>(nav_)) nav->setSelected(stack_.root().kind);
    if (auto* rail = qobject_cast<Rail*>(nav_)) rail->setSelected(stack_.root().kind);
    if (current_ && current_->dest == dest) return;
    PageSlot* leaving = current_;
    if (current_) current_->leave();

    auto* slot = new PageSlot(dest, [this] { polish(); }, library_);
    slot->page = pages_(dest, slot);
    if (stack_.indexOf(dest) > 0) {
        slot->backButton = new IconButton(*ui_, QStringLiteral("arrow_back"), QStringLiteral("Back"), slot);
        connect(slot->backButton, &Pressable::clicked, this, [this] {
            back();
            takeFocus();
        });
    }
    // Fade-through everywhere; rail switches add a short drift the way the selection moved. Pushes and back stay
    // put so things carried across have a fixed place to land.
    switch (stack_.lastMove()) {
        case NavMove::Down: slot->drift->jump(PAGE_DRIFT_PX); break;
        case NavMove::Up: slot->drift->jump(-PAGE_DRIFT_PX); break;
        case NavMove::Forward:
        case NavMove::Back: break;
    }
    slot->drift->to(0);
    fadeThrough(slot->fade, true);
    current_ = slot;
    // Things carry across only when opening a page or going back; rail switches slide whole screens.
    const NavMove move = stack_.lastMove();
    if (leaving && (move == NavMove::Forward || move == NavMove::Back)) shared_->carry(leaving, slot);
    polish();
    emit pageChanged(dest);
}

void AppShell::setNowPlaying(bool on) {
    if (on == nowPlaying_) return;
    nowPlaying_ = on;
    applyModes();
}

void AppShell::setLyrics(bool show, bool expanded) {
    showLyrics_ = show;
    lyricsExpanded_ = show && expanded;
    applyModes();
}

void AppShell::setNowPlayingLayout(NowPlayingLayout layout) { nowPlayingView_->setLayout(layout); }

void AppShell::setLyricsFeed(lyrics::LyricsFeed* feed) { nowPlayingView_->setLyricsFeed(feed); }

void AppShell::setWindowFilled(bool filled) { nowPlayingView_->setWindowFilled(filled); }

void AppShell::setQueueOpen(bool open) {
    if (open == queueOpen_) return;
    queueOpen_ = open;
    if (open) {
        queuePanel_->scrollToCurrent(false);
        queueShown_->to(1, motion::MOVE);
    }
    else queueShown_->to(0, motion::QUICK);
    playerBar_->setQueueOpen(open);
}

// Applies nowPlaying / showLyrics / lyricsExpanded: crossfades pages and Now Playing, sends the bar away.
void AppShell::applyModes() {
    if (nowPlaying_ != nowPlayingShown_) {
        nowPlayingShown_ = nowPlaying_;
        if (nowPlaying_) nowPlayingLayer_->setVisible(true);
        // The bar's case and disc grow into Now Playing's and shrink back into the bar.
        if (nowPlaying_) shared_->carry(playerBar_, nowPlayingView_);
        else shared_->carry(nowPlayingView_, playerBar_);
    }
    fadeThrough(libraryFade_, !nowPlaying_);
    fadeThrough(nowPlayingFade_, nowPlaying_);
    flight_->setShown(!nowPlaying_);
    nowPlayingView_->setLyrics(showLyrics_);
    nowPlayingView_->setLyricsExpanded(showLyrics_ && lyricsExpanded_);
    const double away = nowPlaying_ && !(showLyrics_ && lyricsExpanded_) ? 1 : 0;
    if (glass_.reduceMotion()) barAway_->jump(away);
    else barAway_->to(away, motion::MOVE);
    playerBar_->setArtVisible(!nowPlaying_);
    polish();
}

void AppShell::showNotice(const QString& text) {
    noticeText_->setText(text);
    noticeShown_->to(1, motion::MOVE);
    noticeTimer_.start(NOTICE_MS);
    polish();
}

QString AppShell::notice() const { return noticeShown_->target() > 0 ? noticeText_->text() : QString(); }

double AppShell::chromeTop() const {
    const double header = header_ ? header_->implicitHeight() + GAP * 2 : 0;
    return insets().top + header;
}

void AppShell::claimHeader(QObject* owner, QQuickItem* content) {
    if (header_ && header_ != content) header_->deleteLater();
    headerOwner_ = owner;
    header_ = content;
    content->setParent(headerGlass_);
    content->setParentItem(headerGlass_);
    content->setPosition(QPointF(0, 0));
    connect(content, &QQuickItem::implicitHeightChanged, this, [this] {
        emit chromeTopChanged();
        polish();
    });
    connect(owner, &QObject::destroyed, this, [this, owner] { releaseHeader(owner); });
    emit chromeTopChanged();
    polish();
}

void AppShell::releaseHeader(QObject* owner) {
    if (owner != headerOwner_) return;
    headerOwner_ = nullptr;
    if (header_) header_->deleteLater();
    header_ = nullptr;
    emit chromeTopChanged();
    polish();
}

void AppShell::claimBackdrop(QObject* owner, const QString& coverArt) {
    // Home re-claims on every turn of the shelf; one destroyed-connection per new owner is enough.
    if (owner != backdropOwner_) connect(owner, &QObject::destroyed, this, [this, owner] { releaseBackdrop(owner); });
    backdropOwner_ = owner;
    backdropOverride_ = coverArt;
    updateAmbient();
}

void AppShell::releaseBackdrop(QObject* owner) {
    if (owner != backdropOwner_) return;
    backdropOwner_ = nullptr;
    backdropOverride_.clear();
    updateAmbient();
}

void AppShell::updateAmbient() {
    QString cover = backdropOverride_;
    if (cover.isEmpty()) {
        const services::PlayerState state = player_.state();
        if (const Song* song = state.current(); song && song->coverArt) cover = QString::fromStdString(*song->coverArt);
    }
    if (cover == shownCover_) return;
    shownCover_ = cover;
    ambient_->setCover(cover);
}

void AppShell::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.width() != previous.width() && isCompact(next.width()) != isCompact(previous.width())) {
        emit chromeTopChanged();
    }
    polish();
}

void AppShell::updatePolish() {
    const QSizeF size = this->size();
    const ChromeInsets in = insets();
    const double top = chromeTop();
    const bool chrome = !nowPlaying_;

    for (QQuickItem* layer : {scene_, ambientLayer_, chrome_, static_cast<QQuickItem*>(ground_),
                              static_cast<QQuickItem*>(ambient_), library_, static_cast<QQuickItem*>(flight_),
                              nowPlayingLayer_, static_cast<QQuickItem*>(shared_)}) {
        layer->setPosition(QPointF(0, 0));
        layer->setSize(size);
    }

    const QRectF pages = shell_geometry::pages(size, layout_);
    for (QQuickItem* child : library_->childItems()) {
        auto* slot = dynamic_cast<PageSlot*>(child);
        if (!slot) continue;
        slot->setPosition(QPointF(pages.x(), slot->drift->value()));
        slot->setSize(pages.size());
        // Pages not yet drawn under the glass keep starting below it.
        const bool below = startsBelowChrome(slot->dest.kind);
        const double pageTop = below ? top : 0;
        if (slot->page) {
            slot->page->setPosition(QPointF(0, pageTop));
            slot->page->setSize(QSizeF(pages.width(), std::max(0.0, pages.height() - pageTop)));
            slot->page->setChrome(below ? 0 : top, in.bottom);
        }
        if (slot->backButton) slot->backButton->setPosition(QPointF(BACK_PADDING, pageTop + BACK_PADDING));
    }

    // With lyrics expanded the bar comes back as the transport, so Now Playing stops above it.
    const bool expanded = showLyrics_ && lyricsExpanded_;
    nowPlayingView_->setSize(QSizeF(size.width(), size.height() - (expanded ? in.bottom : 0)));

    topFade_->setVisible(chrome);
    topFade_->setPosition(QPointF(0, 0));
    topFade_->setSize(QSizeF(size.width(), top + GAP));
    const double bottomFade = ISLAND_HEIGHT + GAP * 3;
    bottomFade_->setVisible(chrome);
    bottomFade_->setPosition(QPointF(0, size.height() - bottomFade));
    bottomFade_->setSize(QSizeF(size.width(), bottomFade));

    headerGlass_->setVisible(chrome && header_);
    if (header_) {
        const QRectF rect = shell_geometry::header(size, layout_, header_->implicitHeight());
        headerGlass_->setPosition(rect.topLeft());
        headerGlass_->setSize(rect.size());
        header_->setSize(rect.size());
    }

    if (nav_) {
        nav_->setVisible(chrome);
        if (nav_->implicitWidth() > 0 && nav_->implicitHeight() > 0) {
            nav_->setSize(QSizeF(nav_->implicitWidth(), nav_->implicitHeight()));
        }
        if (auto* nav = qobject_cast<TopNav*>(nav_)) {
            nav->setLabels(!compact());
            nav_->setPosition(shell_geometry::topNav(size, nav_->size()));
        } else {
            nav_->setPosition(shell_geometry::rail(size, nav_->size()));
        }
    }

    const double queue = queueShown_->value();
    scrim_->setVisible(chrome && queue > 0);
    scrim_->setOpacity(queue);
    scrim_->setSize(size);
    scrimHit_->setSize(size);
    const QRectF drawer = shell_geometry::queue(size, layout_);
    queueGlass_->setVisible(chrome && queue > 0);
    queueGlass_->setOpacity(queue);
    queueGlass_->setPosition(QPointF(drawer.x() + (1 - queue) * drawer.width(), drawer.y()));
    queueGlass_->setSize(drawer.size());
    queuePanel_->setSize(drawer.size());

    const double notice = noticeShown_->value();
    const QSizeF pill(noticeText_->implicitWidth() + NOTICE_PAD_X * 2, noticeText_->implicitHeight() + NOTICE_PAD_Y * 2);
    const QPointF at = shell_geometry::notice(size, pill);
    noticeGlass_->setVisible(notice > 0);
    noticeGlass_->setOpacity(notice);
    noticeGlass_->setPosition(QPointF(at.x(), at.y() + (1 - notice) * pill.height()));
    noticeGlass_->setSize(pill);

    const double away = barAway_->value();
    const QRectF bar = shell_geometry::playerBar(size);
    barGlass_->setVisible(away < 1);
    barGlass_->setOpacity(1 - away);
    barGlass_->setPosition(QPointF(bar.x(), bar.y() + away * (ISLAND_HEIGHT + GAP)));
    barGlass_->setSize(bar.size());
    playerBar_->setSize(bar.size());
    playerBar_->setCompact(compact());
}

void AppShell::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change != ItemSceneChange) return;
    disconnect(focusWatch_);
    if (!data.window) return;
    // Whenever the focused control leaves the screen (a page swapped), focus would fall out of the shell and every
    // shortcut would go dead; take it back instead.
    focusWatch_ = connect(data.window, &QQuickWindow::activeFocusItemChanged, this, [this] {
        QQuickItem* focused = window() ? window()->activeFocusItem() : nullptr;
        if (!focused || focused == window()->contentItem()) takeFocus();
    });
    takeFocus();
}

void AppShell::takeFocus() {
    if (isVisible()) forceActiveFocus();
}

void AppShell::keyPressEvent(QKeyEvent* event) {
    const services::PlayerState state = player_.state();
    switch (shortcutFor(event->key(), event->modifiers(), state.current() != nullptr)) {
        case Shortcut::None:
            event->setAccepted(!nowPlaying_ && current_ && current_->page && current_->page->pageKey(event->key()));
            return;
        case Shortcut::Unhandled: event->ignore(); return;
        case Shortcut::MixFromCurrent: player_.mixFromCurrent(); break;
        case Shortcut::ToggleLyrics:
            if (nowPlaying_ && showLyrics_) {
                showLyrics_ = false;
                lyricsExpanded_ = false;
            } else {
                if (!nowPlaying_) lyricsExpanded_ = false;
                showLyrics_ = true;
                nowPlaying_ = true;
            }
            applyModes();
            break;
        case Shortcut::Search:
            nowPlaying_ = false;
            applyModes();
            root(Dest{Dest::Kind::Search, {}});
            break;
        case Shortcut::VolumeUp: player_.setVolume(std::min(state.volume + VOLUME_STEP, 100)); break;
        case Shortcut::VolumeDown: player_.setVolume(std::max(state.volume - VOLUME_STEP, 0)); break;
        case Shortcut::SeekForward: {
            std::int64_t to = state.positionMs + SEEK_STEP_MS;
            if (state.durationMs > 0) to = std::min(to, state.durationMs - 1'000);
            player_.seek(to);
            break;
        }
        case Shortcut::SeekBack: player_.seek(std::max<std::int64_t>(state.positionMs - SEEK_STEP_MS, 0)); break;
        case Shortcut::Escape:
            if (nowPlaying_ && showLyrics_ && lyricsExpanded_) {
                lyricsExpanded_ = false;
                applyModes();
            } else if (nowPlaying_) {
                nowPlaying_ = false;
                applyModes();
            } else if (!back()) {
                event->ignore();
                return;
            }
            break;
        case Shortcut::TogglePlay: player_.toggle(); break;
    }
    event->accept();
}

void AppShell::mouseBack() {
    if (nowPlaying_ && showLyrics_ && lyricsExpanded_) lyricsExpanded_ = false;
    else if (nowPlaying_) nowPlaying_ = false;
    else {
        back();
        return;
    }
    applyModes();
}

void AppShell::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::BackButton) {
        event->ignore();
        return;
    }
    mouseBack();
    event->accept();
}

// The mouse's Back button works wherever the pointer is, before any control under it sees the press.
bool AppShell::childMouseEventFilter(QQuickItem*, QEvent* event) {
    if (event->type() != QEvent::MouseButtonPress) return false;
    if (static_cast<QMouseEvent*>(event)->button() != Qt::BackButton) return false;
    mouseBack();
    return true;
}

}  // namespace apollo::ui
