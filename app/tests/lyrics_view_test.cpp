// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QQuickItem>
#include <QThread>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/lyrics/lyric_row.hpp"
#include "apollo/ui/lyrics/lyrics_feed.hpp"
#include "apollo/ui/lyrics/lyrics_timing.hpp"
#include "apollo/ui/lyrics/lyrics_view.hpp"
#include "apollo/ui/player/now_playing.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;
using namespace apollo::ui::lyrics;
using Catch::Approx;

namespace {

class LyricsPlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    std::int64_t seekedTo = -1;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t ms) override { seekedTo = ms; }
    void jumpTo(int) override {}
    void setVolume(int) override {}
    /// Song `id` loaded, paused at `positionMs`.
    void at(const std::string& id, std::int64_t positionMs) {
        s.queue = {Song{.id = id, .title = "Song " + id, .artist = "Artist"}};
        s.index = 0;
        s.positionMs = positionMs;
        s.durationMs = 200'000;
        s.playing = false;
        emit stateChanged();
    }
};

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

Word word(std::int64_t start, std::int64_t end, const std::string& text) { return Word{start, end, text}; }

/// Three lines with word timings, a long silence after the first, a blank line and a line without words.
Lyrics wordLyrics() {
    Lyrics l;
    l.synced = true;
    l.lines = {
        LyricLine{1'000, "one two three", std::vector<Word>{word(1'000, 1'400, "one"), word(1'500, 1'900, "two"),
                                                            word(2'000, 2'600, "three")}},
        LyricLine{9'000, "four five", std::vector<Word>{word(9'000, 9'500, "four"), word(9'600, 10'000, "five")}},
        LyricLine{11'000, "", std::nullopt},
        LyricLine{12'000, "six", std::nullopt},
    };
    return l;
}

Lyrics plainLyrics() {
    Lyrics l;
    l.synced = false;
    l.lines = {LyricLine{std::nullopt, "first line", std::nullopt}, LyricLine{std::nullopt, "", std::nullopt},
               LyricLine{std::nullopt, "second line", std::nullopt}};
    return l;
}

/// Answers from a table, on the feed's worker; songs not in it have no lyrics. Upgrades come from a second table.
class TableSource : public LyricsSource {
public:
    std::map<std::string, Lyrics> lyricsFor;
    std::map<std::string, Lyrics> upgradeFor;
    std::optional<Lyrics> lyrics(const Song& song) override {
        const auto it = lyricsFor.find(song.id);
        return it != lyricsFor.end() ? std::optional(it->second) : std::nullopt;
    }
    void upgrades(const Song& song, const OnUpgrade& onUpgrade) override {
        const auto it = upgradeFor.find(song.id);
        if (it != upgradeFor.end()) onUpgrade(it->second);
    }
};

/// Runs the event loop until `done` or two seconds pass.
bool waitFor(const std::function<bool()>& done) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < 2'000) {
        QCoreApplication::processEvents();
        QThread::msleep(5);
    }
    return done();
}

bool press(QQuickItem& item, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent event(QEvent::KeyPress, key, modifiers);
    event.ignore();
    QCoreApplication::sendEvent(&item, &event);
    return event.isAccepted();
}

struct TestNowPlaying : NowPlaying {
    using NowPlaying::NowPlaying;
    using NowPlaying::updatePolish;
};

IconButton* buttonNamed(QQuickItem& root, const QString& name) {
    for (auto* b : root.findChildren<IconButton*>()) {
        if (b->objectName() == name) return b;
    }
    return nullptr;
}

}  // namespace

TEST_CASE("lyric rows add a break after a long silence", "[lyrics]") {
    const Lyrics l = wordLyrics();
    const std::vector<Row> rows = rowsOf(l);
    // 9000 - 2600 > 5 s, so a break after line 0, taking the focus 500 ms after its last word.
    CHECK(rows == std::vector<Row>{{Row::Kind::Line, 0}, {Row::Kind::Break, 0, 3'100}, {Row::Kind::Line, 1},
                                   {Row::Kind::Line, 2}, {Row::Kind::Line, 3}});
    CHECK(seekTarget(l, rows[0]) == 1'000);
    CHECK(seekTarget(l, rows[1]) == 9'000);  // a break seeks to the line after it
    CHECK(seekTarget(plainLyrics(), Row{Row::Kind::Line, 0}) == std::nullopt);
}

TEST_CASE("the focus row follows the time, breaks included", "[lyrics]") {
    const Lyrics l = wordLyrics();
    const std::vector<Row> rows = rowsOf(l);
    CHECK(focusRow(l, rows, 999) == -1);
    CHECK(focusRow(l, rows, 1'000) == 0);
    CHECK(focusRow(l, rows, 3'099) == 0);
    CHECK(focusRow(l, rows, 3'100) == 1);
    CHECK(focusRow(l, rows, 9'100) == 2);
    CHECK(focusRow(l, rows, 12'500) == 4);
    CHECK(focusRow(plainLyrics(), rowsOf(plainLyrics()), 5'000) == -1);
}

TEST_CASE("the sweep fills the sung word by its share of its time", "[lyrics]") {
    const Lyrics l = wordLyrics();
    // 1200: "one" (1000-1400) is half sung, the rest not reached.
    CHECK(sweep(l, 0, 0, 1'200) == Approx(0.5));
    CHECK(sweep(l, 0, 1, 1'200) == 0);
    // 1700: "one" done, "two" (1500-1900) half, "three" not reached.
    CHECK(sweep(l, 0, 0, 1'700) == 1);
    CHECK(sweep(l, 0, 1, 1'700) == Approx(0.5));
    CHECK(sweep(l, 0, 2, 1'700) == 0);
    // Between words the last one started stays full; other lines are all done or all to come.
    CHECK(sweep(l, 0, 1, 1'950) == 1);
    CHECK(sweep(l, 0, 2, 9'100) == 1);
    CHECK(sweep(l, 1, 0, 1'700) == 0);
    CHECK(sweepable(l.lines[0]));
    CHECK_FALSE(sweepable(l.lines[3]));
}

TEST_CASE("words flow into centred rows; the edge fade and the break pulse", "[lyrics]") {
    const auto boxes = flow({50, 50, 50}, 10, 20, 120, false);
    REQUIRE(boxes.size() == 3);
    CHECK(boxes[0] == QRectF(0, 0, 50, 20));
    CHECK(boxes[1] == QRectF(60, 0, 50, 20));
    CHECK(boxes[2] == QRectF(0, 20, 50, 20));
    const auto centred = flow({50, 50, 50}, 10, 20, 120, true);
    CHECK(centred[0].x() == 5);   // 110 wide in 120
    CHECK(centred[2].x() == 35);  // 50 wide in 120

    CHECK(fadeMask(0, 400) == 0);
    CHECK(fadeMask(10, 400) == Approx(0.5));
    CHECK(fadeMask(200, 400) == 1);
    CHECK(fadeMask(400, 400) == 0);
    CHECK(pulse(0) == Approx(PULSE_LOW));
    CHECK(pulse(900) == Approx(1));
    CHECK(pulse(1'800) == Approx(PULSE_LOW));
}

TEST_CASE("the view shows the sung word's fill and seeks on click", "[lyrics]") {
    QQuickItem root;
    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, true);
    LyricsPlayer player;
    LyricsView view(glass, player, &root);
    view.setSize(QSizeF(420, 300));
    // The view leads the audio by 120 ms: a report of 1580 is judged at 1700.
    player.at("s1", 1'700 - LEAD_MS);
    view.setActive(true);
    view.showLyrics(wordLyrics());

    REQUIRE(view.rowItems().size() == 5);
    CHECK(view.focus() == 0);
    LyricRow* first = view.rowItems()[0];
    CHECK(first->active());
    CHECK_FALSE(view.rowItems()[2]->active());
    // With reduced motion a started word shows full; the half-sung "two" is 1, "three" 0.
    CHECK(first->fills() == std::vector<float>{1, 1, 0});
    CHECK(first->fontSize() == lyrics::ACTIVE_SIZE);
    CHECK(view.rowItems()[2]->fontSize() == lyrics::SIZE);

    SECTION("with motion the fill is the exact fraction") {
        glass.set(GlassStyle::Balanced, false);
        view.tick(0);
        REQUIRE(first->fills().size() == 3);
        CHECK(first->fills()[0] == 1);
        CHECK(first->fills()[1] == Approx(0.5));
        CHECK(first->fills()[2] == 0);
    }
    SECTION("the break after the first line takes the focus") {
        player.at("s1", 3'200);
        CHECK(view.focus() == 1);
        CHECK(view.rowItems()[1]->kind() == LyricRow::Kind::Break);
        CHECK(first->fills().empty());
    }
    SECTION("a click on a line seeks to its start, on a break to the next line") {
        emit view.rowItems()[2]->clicked();
        CHECK(player.seekedTo == 9'000);
        emit view.rowItems()[1]->clicked();
        CHECK(player.seekedTo == 9'000);
        emit view.rowItems()[0]->clicked();
        CHECK(player.seekedTo == 1'000);
        CHECK(view.following());
    }
    SECTION("the focus is a third of the way down") {
        player.at("s1", 9'500);
        CHECK(view.focus() == 2);
        const double top = view.rowItems()[2]->y() - view.scrollOffset();
        CHECK(top == Approx(100).margin(1));
    }
}

TEST_CASE("unsynced lyrics are a plain list with no focus", "[lyrics]") {
    QQuickItem root;
    GlassPrefs glass;
    LyricsPlayer player;
    LyricsView view(glass, player, &root);
    view.setSize(QSizeF(420, 600));
    player.at("s1", 5'000);
    view.showLyrics(plainLyrics());
    REQUIRE(view.rowItems().size() == 3);
    CHECK(view.focus() == -1);
    CHECK(view.rowItems()[1]->kind() == LyricRow::Kind::Spacer);
    for (LyricRow* row : view.rowItems()) CHECK_FALSE(row->active());
    emit view.rowItems()[0]->clicked();
    CHECK(player.seekedTo == -1);
}

TEST_CASE("lyrics load on the feed's workers, upgrade, and say when there are none", "[lyrics]") {
    QQuickItem root;
    GlassPrefs glass;
    LyricsPlayer player;
    auto source = std::make_unique<TableSource>();
    Lyrics lineOnly = wordLyrics();
    for (LyricLine& line : lineOnly.lines) line.words.reset();
    source->lyricsFor["s1"] = lineOnly;
    source->upgradeFor["s1"] = wordLyrics();
    LyricsFeed feed(std::move(source));
    LyricsView view(glass, player, &root);
    view.setSize(QSizeF(420, 600));
    view.setFeed(&feed);
    player.at("s1", 0);

    // Nothing loads until the lyrics are shown.
    QCoreApplication::processEvents();
    CHECK_FALSE(view.lyrics());
    view.setActive(true);
    REQUIRE(waitFor([&] { return view.lyrics() && view.lyrics()->hasWords(); }));
    CHECK(*view.lyrics() == wordLyrics());

    player.at("s2", 0);
    CHECK_FALSE(view.lyrics());
    REQUIRE(waitFor([&] { return !view.message().isEmpty(); }));
    CHECK(view.message() == "No lyrics found for this song");
}

TEST_CASE("expanding the lyrics: the button, the wide look, Esc and Ctrl+L", "[lyrics]") {
    QQuickItem root;
    GlassPrefs glass;
    glass.set(GlassStyle::Balanced, true);
    NoCovers covers;
    Backdrop backdrop{&root, &root};
    UiContext ui{glass, covers, backdrop, backdrop};
    LyricsPlayer player;
    player.at("s1", 0);

    SECTION("Now Playing asks, and spreads the lyrics over the window") {
        TestNowPlaying np(ui, player, &root);
        np.setSize(QSizeF(1280, 820));
        np.setLyrics(true);
        np.updatePolish();
        CHECK(np.lyricsView()->width() == 420 - 2 * 16);
        CHECK(np.lyricsView()->scale() == 1);

        bool asked = false;
        QObject::connect(&np, &NowPlaying::lyricsExpandRequested, [&](bool on) { asked = on; });
        IconButton* expand = buttonNamed(np, "Expand lyrics");
        REQUIRE(expand);
        emit expand->clicked();
        CHECK(asked);

        np.setLyricsExpanded(true);
        np.updatePolish();
        CHECK(np.lyricsView()->width() == 1280);
        CHECK(np.lyricsView()->scale() == Approx(1.2));
        CHECK(np.lyricsView()->centred());
        REQUIRE(buttonNamed(np, "Collapse lyrics"));

        np.setLyricsExpanded(false);
        np.updatePolish();
        CHECK(np.lyricsView()->width() == 420 - 2 * 16);
        CHECK_FALSE(np.lyricsView()->centred());
    }
    SECTION("Spread has no panel glass, so its lyrics use the whole panel width") {
        TestNowPlaying np(ui, player, &root);
        np.setLayout(parseNowPlayingLayout("Spread"));
        CHECK(np.layout() == NowPlayingLayout::Spread);
        CHECK(parseNowPlayingLayout("Card") == NowPlayingLayout::Card);
        np.setSize(QSizeF(1280, 820));
        np.setLyrics(true);
        np.updatePolish();
        CHECK(np.lyricsView()->width() == 420);
    }
    SECTION("the shell keeps the state; Esc collapses first, Ctrl+L closes the lyrics") {
        AppShell shell(glass, covers, player, ShellLayout::TopBar);
        shell.setSize(QSizeF(1280, 820));
        shell.setNowPlaying(true);
        shell.setLyrics(true, false);
        emit buttonNamed(*shell.nowPlayingView(), "Expand lyrics")->clicked();
        CHECK(shell.lyricsExpanded());
        CHECK(shell.nowPlayingView()->lyricsExpanded());

        REQUIRE(press(shell, Qt::Key_Escape));
        CHECK(shell.nowPlaying());
        CHECK(shell.showingLyrics());
        CHECK_FALSE(shell.lyricsExpanded());
        CHECK_FALSE(shell.nowPlayingView()->lyricsExpanded());

        emit buttonNamed(*shell.nowPlayingView(), "Expand lyrics")->clicked();
        REQUIRE(press(shell, Qt::Key_L, Qt::ControlModifier));
        CHECK_FALSE(shell.showingLyrics());
        CHECK_FALSE(shell.lyricsExpanded());
        CHECK_FALSE(shell.nowPlayingView()->lyricsExpanded());
    }
}
