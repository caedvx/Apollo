// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QKeyEvent>
#include <vector>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_stack.hpp"
#include "apollo/ui/shell/shell_layout.hpp"
#include "apollo/ui/shell/shortcuts.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

Dest dest(Dest::Kind kind, const char* id = "") { return Dest{kind, QString::fromLatin1(id)}; }

class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    int toggles = 0;
    int mixes = 0;
    std::vector<std::int64_t> seeks;
    std::vector<int> volumes;

    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override { ++mixes; }
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override { ++toggles; }
    void next() override {}
    void previous() override {}
    void seek(std::int64_t ms) override { seeks.push_back(ms); }
    void jumpTo(int) override {}
    void setVolume(int percent) override { volumes.push_back(percent); }
};

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

bool press(QQuickItem& item, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent event(QEvent::KeyPress, key, modifiers);
    event.ignore();
    QCoreApplication::sendEvent(&item, &event);
    return event.isAccepted();
}

}  // namespace

TEST_CASE("open pushes once, back pops to the root", "[shell]") {
    PageStack stack;
    REQUIRE(stack.current() == dest(Dest::Kind::Home));
    stack.open(dest(Dest::Kind::Album, "a1"));
    stack.open(dest(Dest::Kind::Album, "a1"));
    REQUIRE(stack.size() == 2);
    REQUIRE(stack.lastMove() == NavMove::Forward);
    stack.open(dest(Dest::Kind::Artist, "r1"));
    REQUIRE(stack.indexOf(dest(Dest::Kind::Artist, "r1")) == 2);
    REQUIRE(stack.back());
    REQUIRE(stack.lastMove() == NavMove::Back);
    REQUIRE(stack.current() == dest(Dest::Kind::Album, "a1"));
    REQUIRE(stack.back());
    REQUIRE_FALSE(stack.back());
    REQUIRE(stack.size() == 1);
}

TEST_CASE("rail switches drift down the rail order or up against it", "[shell]") {
    PageStack stack;
    stack.open(dest(Dest::Kind::Album, "a1"));
    stack.reset(dest(Dest::Kind::Songs));
    REQUIRE(stack.size() == 1);
    REQUIRE(stack.lastMove() == NavMove::Down);
    stack.reset(dest(Dest::Kind::Search));
    REQUIRE(stack.lastMove() == NavMove::Up);
    stack.reset(dest(Dest::Kind::Search));
    REQUIRE(stack.lastMove() == NavMove::Down);
    stack.reset(dest(Dest::Kind::Settings));
    REQUIRE(stack.lastMove() == NavMove::Down);
    REQUIRE(railIndex(Dest::Kind::Settings) == 7);
    REQUIRE(railIndex(Dest::Kind::Album) == -1);
}

TEST_CASE("chrome insets follow the shell layout", "[shell]") {
    REQUIRE(chromeInsets(ShellLayout::TopBar) == ChromeInsets{12, 64, 12, 96});
    REQUIRE(chromeInsets(ShellLayout::Islands) == ChromeInsets{84, 0, 12, 96});
    REQUIRE(parseShellLayout("Islands") == ShellLayout::Islands);
    REQUIRE(parseShellLayout("TopBar") == ShellLayout::TopBar);
    REQUIRE(parseShellLayout("nonsense") == ShellLayout::TopBar);
    REQUIRE(isCompact(999));
    REQUIRE_FALSE(isCompact(1000));
}

TEST_CASE("chrome geometry", "[shell]") {
    const QSizeF window(1280, 820);
    REQUIRE(shell_geometry::playerBar(window) == QRectF(20, 736, 1240, 72));
    REQUIRE(shell_geometry::playerBar(QSizeF(900, 600)) == QRectF(12, 516, 876, 72));
    REQUIRE(shell_geometry::queue(window, ShellLayout::TopBar) == QRectF(928, 76, 340, 648));
    REQUIRE(shell_geometry::queue(window, ShellLayout::Islands) == QRectF(928, 12, 340, 712));
    REQUIRE(shell_geometry::topNav(window, QSizeF(700, 52)) == QPointF(290, 12));
    REQUIRE(shell_geometry::rail(window, QSizeF(60, 400)) == QPointF(12, 168));
    REQUIRE(shell_geometry::notice(window, QSizeF(200, 34)) == QPointF(540, 820 - 102 - 34));
    REQUIRE(shell_geometry::header(window, ShellLayout::TopBar, 50) == QRectF(26, 76, 1228, 50));
    REQUIRE(shell_geometry::header(window, ShellLayout::Islands, 50) == QRectF(98, 12, 1156, 50));
    REQUIRE(shell_geometry::pages(window, ShellLayout::Islands) == QRectF(84, 0, 1184, 820));
}

TEST_CASE("shortcut table", "[shell]") {
    const auto ctrl = Qt::ControlModifier;
    const auto shift = Qt::ShiftModifier;
    REQUIRE(shortcutFor(Qt::Key_M, ctrl, false) == Shortcut::MixFromCurrent);
    REQUIRE(shortcutFor(Qt::Key_L, ctrl, false) == Shortcut::ToggleLyrics);
    REQUIRE(shortcutFor(Qt::Key_F, ctrl, false) == Shortcut::Search);
    REQUIRE(shortcutFor(Qt::Key_Up, ctrl, false) == Shortcut::VolumeUp);
    REQUIRE(shortcutFor(Qt::Key_Down, ctrl, false) == Shortcut::VolumeDown);
    REQUIRE(shortcutFor(Qt::Key_Space, ctrl, true) == Shortcut::Unhandled);
    REQUIRE(shortcutFor(Qt::Key_Right, shift, true) == Shortcut::SeekForward);
    REQUIRE(shortcutFor(Qt::Key_Left, shift, true) == Shortcut::SeekBack);
    REQUIRE(shortcutFor(Qt::Key_Right, shift, false) == Shortcut::None);
    REQUIRE(shortcutFor(Qt::Key_Right, Qt::NoModifier, true) == Shortcut::None);
    REQUIRE(shortcutFor(Qt::Key_Space, shift, true) == Shortcut::TogglePlay);
    REQUIRE(shortcutFor(Qt::Key_Slash, Qt::NoModifier, false) == Shortcut::Search);
    REQUIRE(shortcutFor(Qt::Key_Escape, Qt::NoModifier, false) == Shortcut::Escape);
    REQUIRE(shortcutFor(Qt::Key_Space, Qt::NoModifier, false) == Shortcut::TogglePlay);
    REQUIRE(shortcutFor(Qt::Key_A, Qt::NoModifier, false) == Shortcut::None);
}

TEST_CASE("the shell acts on its shortcuts", "[shell]") {
    GlassPrefs glass;
    NoCovers covers;
    FakePlayer player;
    player.s.volume = 50;
    AppShell shell(glass, covers, player, ShellLayout::TopBar);
    shell.setSize(QSizeF(1280, 820));

    REQUIRE(press(shell, Qt::Key_Space));
    REQUIRE(player.toggles == 1);
    REQUIRE(press(shell, Qt::Key_Up, Qt::ControlModifier));
    REQUIRE(press(shell, Qt::Key_Down, Qt::ControlModifier));
    REQUIRE(player.volumes == std::vector<int>{55, 45});
    player.s.volume = 98;
    press(shell, Qt::Key_Up, Qt::ControlModifier);
    REQUIRE(player.volumes.back() == 100);

    // Seeking needs a song; it stops a second short of the end and never goes below zero.
    REQUIRE_FALSE(press(shell, Qt::Key_Right, Qt::ShiftModifier));
    REQUIRE(player.seeks.empty());
    player.s.queue = {Song{.id = "s1", .title = "One"}};
    player.s.index = 0;
    player.s.positionMs = 5'000;
    player.s.durationMs = 12'000;
    press(shell, Qt::Key_Right, Qt::ShiftModifier);
    press(shell, Qt::Key_Left, Qt::ShiftModifier);
    REQUIRE(player.seeks == std::vector<std::int64_t>{11'000, 0});

    REQUIRE(press(shell, Qt::Key_M, Qt::ControlModifier));
    REQUIRE(player.mixes == 1);
    REQUIRE_FALSE(press(shell, Qt::Key_Q, Qt::ControlModifier));
}

TEST_CASE("the shell's navigation keys: search, lyrics, escape", "[shell]") {
    GlassPrefs glass;
    NoCovers covers;
    FakePlayer player;
    AppShell shell(glass, covers, player, ShellLayout::Islands);
    shell.setSize(QSizeF(1280, 820));
    std::vector<Dest> shown;
    QObject::connect(&shell, &AppShell::pageChanged, [&](const Dest& d) { shown.push_back(d); });

    shell.open(dest(Dest::Kind::Album, "a1"));
    REQUIRE(shell.stack().size() == 2);
    REQUIRE(press(shell, Qt::Key_Escape));
    REQUIRE(shell.stack().size() == 1);
    REQUIRE_FALSE(press(shell, Qt::Key_Escape));

    REQUIRE(press(shell, Qt::Key_L, Qt::ControlModifier));
    REQUIRE(shell.nowPlaying());
    REQUIRE(shell.showingLyrics());
    REQUIRE(press(shell, Qt::Key_L, Qt::ControlModifier));
    REQUIRE(shell.nowPlaying());
    REQUIRE_FALSE(shell.showingLyrics());

    shell.setLyrics(true, true);
    REQUIRE(press(shell, Qt::Key_Escape));
    REQUIRE(shell.nowPlaying());
    REQUIRE_FALSE(shell.lyricsExpanded());
    REQUIRE(press(shell, Qt::Key_Escape));
    REQUIRE_FALSE(shell.nowPlaying());

    shell.setNowPlaying(true);
    REQUIRE(press(shell, Qt::Key_Slash));
    REQUIRE_FALSE(shell.nowPlaying());
    REQUIRE(shell.stack().current() == dest(Dest::Kind::Search));
    REQUIRE(shell.stack().lastMove() == NavMove::Down);
    REQUIRE(shown == std::vector<Dest>{dest(Dest::Kind::Album, "a1"), dest(Dest::Kind::Home), dest(Dest::Kind::Search)});
}

TEST_CASE("chromeTop grows with a page header and shrinks when it is released", "[shell]") {
    GlassPrefs glass;
    NoCovers covers;
    FakePlayer player;
    AppShell shell(glass, covers, player, ShellLayout::TopBar);
    REQUIRE(shell.chromeTop() == 64);
    QObject owner;
    auto* header = new QQuickItem;
    header->setImplicitHeight(40);
    shell.claimHeader(&owner, header);
    REQUIRE(shell.chromeTop() == 64 + 40 + 24);
    QObject stranger;
    shell.releaseHeader(&stranger);
    REQUIRE(shell.chromeTop() == 128);
    shell.releaseHeader(&owner);
    REQUIRE(shell.chromeTop() == 64);
}
