// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QQuickItem>
#include <algorithm>
#include <string>
#include <vector>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/player/now_playing.hpp"
#include "apollo/ui/player/queue_panel.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    std::vector<std::string> calls;
    int jumpedTo = -1;
    std::int64_t seekedTo = -1;
    int volumeSet = -1;
    std::string mixedFrom;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override { calls.push_back("mixFromCurrent"); }
    void mixFrom(const std::string& id, SeedType, const std::optional<std::string>&) override { mixedFrom = id; }
    void toggle() override { calls.push_back("toggle"); }
    void next() override { calls.push_back("next"); }
    void previous() override { calls.push_back("previous"); }
    void seek(std::int64_t ms) override { seekedTo = ms; }
    void jumpTo(int index) override { jumpedTo = index; }
    void setVolume(int v) override { volumeSet = v; }
    void set(services::PlayerState next) {
        s = std::move(next);
        emit stateChanged();
    }
};

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

Song song(int n, int seconds = 200) {
    return Song{.id = "s" + std::to_string(n), .title = "Song " + std::to_string(n), .artist = "Artist " + std::to_string(n),
                .album = "Album", .durationSec = seconds};
}

/// `count` songs of 200 s, the one at `index` current, 50 s into it.
services::PlayerState queueOf(int count, int index) {
    services::PlayerState s;
    for (int i = 0; i < count; ++i) s.queue.push_back(song(i));
    s.index = index;
    s.playing = true;
    s.positionMs = 50'000;
    s.durationMs = 200'000;
    return s;
}

bool showsText(QQuickItem* root, const QString& text) {
    const auto texts = root->findChildren<Text*>();
    return std::ranges::any_of(texts, [&](Text* t) { return t->isVisible() && t->text() == text; });
}

/// Lays out at once, as Qt would before the next frame.
struct TestPanel : QueuePanel {
    using QueuePanel::QueuePanel;
    using QueuePanel::updatePolish;
};
struct TestNowPlaying : NowPlaying {
    using NowPlaying::NowPlaying;
    using NowPlaying::updatePolish;
};

struct Fixture {
    QQuickItem root;
    GlassPrefs prefs;
    NoCovers covers;
    Backdrop backdrop{&root, &root};
    UiContext ui{prefs, covers, backdrop, backdrop};
    FakePlayer fake;
};

}  // namespace

TEST_CASE("time left in the queue rounds up to minutes, as the old app's remaining()", "[queue]") {
    services::PlayerState s = queueOf(30, 15);
    // Songs 15..29: 15 × 200 s = 3000 s, less the 50 s played = 2950 s → 49.2 min, shown as 50.
    CHECK(queue::remaining(s) == "50 min");
    CHECK(queue::upcomingCount(s) == 14);
    CHECK(queue::firstUpcoming(s) == 16);
    CHECK(queue::subtitle(s) == "14 songs · 50 min");

    s.mixSeed = "Come Together";
    CHECK(queue::subtitle(s) == "Mix from Come Together · 14 songs · 50 min");

    s = queueOf(30, 0);  // 6000 s - 50 s = 5950 s → 99.2 min
    CHECK(queue::remaining(s) == "1 h 40 min");
    s.positionMs = 6'000'000;  // never negative
    CHECK(queue::remaining(s) == "0 min");

    // Songs without a duration count as 0; nothing current counts from the start.
    s = queueOf(3, -1);
    s.queue[1].durationSec.reset();
    s.positionMs = 0;
    CHECK(queue::remaining(s) == "7 min");  // 400 s
    CHECK(queue::upcomingCount(s) == 2);
    CHECK(queue::subtitle(services::PlayerState{}).isEmpty());
}

TEST_CASE("the queue panel shows the current song and the ones after it", "[queue]") {
    Fixture f;
    f.fake.s = queueOf(30, 15);
    TestPanel panel(f.ui, f.fake, true, &f.root);
    panel.setSize(QSizeF(340, 700));
    panel.updatePolish();
    VirtualList* list = panel.list();
    list->relayout();

    CHECK(showsText(&panel, "Up next"));
    CHECK(showsText(&panel, "14 songs · 50 min"));
    CHECK(showsText(&panel, "Now playing"));
    CHECK(showsText(&panel, "Song 15"));
    REQUIRE(list->count() == 14);
    auto* first = static_cast<QueueRow*>(list->itemAt(0));
    REQUIRE(first != nullptr);
    CHECK(first->song().id == "s16");
    CHECK(first->queueIndex() == 16);
    CHECK(showsText(first, "3:20"));
    // Played songs stay in the queue but are not listed.
    CHECK_FALSE(showsText(&panel, "Song 3"));

    SECTION("a click jumps to that song's place in the whole queue") {
        auto* third = static_cast<QueueRow*>(list->itemAt(2));
        emit third->clicked();
        CHECK(f.fake.jumpedTo == 18);
    }
    SECTION("it follows the player and goes back to the top when the song changes") {
        list->scrollTo(200);
        CHECK(list->offset() == 200);
        f.fake.set(queueOf(30, 16));
        CHECK(list->count() == 13);
        list->relayout();
        CHECK(static_cast<QueueRow*>(list->itemAt(0))->queueIndex() == 17);
        CHECK(showsText(&panel, "Song 16"));
        panel.scrollToCurrent(false);
        CHECK(list->offset() == 0);
    }
    SECTION("an empty queue says so") {
        f.fake.set(queueOf(1, 0));
        CHECK(list->count() == 0);
        CHECK(showsText(&panel, "Nothing queued. Start a mix from any"));
    }
}

TEST_CASE("Now Playing's card drives the player", "[now-playing]") {
    Fixture f;
    f.fake.s = queueOf(30, 15);
    f.fake.s.queue[15].starred = false;
    f.fake.s.volume = 64;
    TestNowPlaying np(f.ui, f.fake, &f.root);
    np.setSize(QSizeF(1280, 820));
    np.updatePolish();

    CHECK(showsText(&np, "Song 15"));
    CHECK(showsText(&np, "Artist 15 · Album"));
    CHECK(showsText(&np, "0:50"));
    CHECK(showsText(&np, "3:20"));

    auto button = [&](const QString& name) {
        for (auto* b : np.findChildren<IconButton*>()) {
            if (b->objectName() == name) return b;
        }
        return static_cast<IconButton*>(nullptr);
    };
    auto sliders = np.findChildren<ThinSlider*>();
    REQUIRE(sliders.size() == 2);

    SECTION("transport") {
        emit button("Previous")->clicked();
        emit np.findChildren<PlayButton*>().at(0)->clicked();
        emit button("Next")->clicked();
        CHECK(f.fake.calls == std::vector<std::string>{"previous", "toggle", "next"});
    }
    SECTION("seek shows the target while dragged and seeks on release") {
        emit sliders.at(0)->moved(0.5);
        CHECK(showsText(&np, "1:40"));
        CHECK(f.fake.seekedTo == -1);
        emit sliders.at(0)->committed(0.5);
        CHECK(f.fake.seekedTo == 100'000);
    }
    SECTION("volume and mute") {
        emit sliders.at(1)->moved(0.3);
        CHECK(f.fake.volumeSet == 30);
        emit button("Mute")->clicked();
        CHECK(f.fake.volumeSet == 0);
    }
    SECTION("Mix this mixes from the current song") {
        emit np.findChildren<PillButton*>().at(0)->clicked();
        CHECK(f.fake.calls == std::vector<std::string>{"mixFromCurrent"});
    }
    SECTION("heart and stars go out as signals") {
        bool starred = false;
        int stars = -1;
        QObject::connect(&np, &NowPlaying::starToggled, [&](bool on) { starred = on; });
        QObject::connect(&np, &NowPlaying::rated, [&](int n) { stars = n; });
        emit button("Add to favourites")->clicked();
        CHECK(starred);
        auto starButtons = np.findChildren<player::RatingStars*>().at(0)->findChildren<Pressable*>();
        REQUIRE(starButtons.size() == 5);
        emit starButtons.at(2)->clicked();
        CHECK(stars == 3);
    }
    SECTION("the side panel lists what's next and switches to lyrics") {
        CHECK(np.queue()->list()->count() == 14);
        CHECK_FALSE(showsText(&np, "Now playing"));  // the card is the current song here
        bool lyrics = false;
        QObject::connect(&np, &NowPlaying::lyricsRequested, [&](bool on) { lyrics = on; });
        np.setLyrics(true);
        CHECK(np.showingLyrics());
        CHECK_FALSE(np.queue()->isVisible());
        CHECK(lyrics == false);
    }
    SECTION("nothing playing") {
        f.fake.set(services::PlayerState{});
        CHECK(showsText(&np, "Nothing playing"));
        CHECK_FALSE(np.findChildren<PillButton*>().at(0)->isVisible());
    }
}
