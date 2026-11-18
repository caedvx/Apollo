// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QQuickItem>
#include <string>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/player/now_playing.hpp"
#include "apollo/ui/player/now_playing_case.hpp"
#include "apollo/ui/player/queue_panel.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;
using Catch::Approx;

namespace {

class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t) override {}
    void jumpTo(int) override {}
    void setVolume(int) override {}
    void set(services::PlayerState next) {
        s = std::move(next);
        emit stateChanged();
    }
};

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

/// Three songs per album: s0..s2 on album a0, s3..s5 on a1, and so on.
services::PlayerState albumsQueue(int index, bool playing = true) {
    services::PlayerState s;
    for (int i = 0; i < 9; ++i) {
        const std::string album = "a" + std::to_string(i / 3);
        s.queue.push_back(Song{.id = "s" + std::to_string(i), .title = "Song " + std::to_string(i), .artist = "Artist",
                               .album = "Album " + album, .albumId = album, .coverArt = "cover-" + album,
                               .durationSec = 200});
    }
    s.index = index;
    s.playing = playing;
    s.durationMs = 200'000;
    return s;
}

struct TestNowPlaying : NowPlaying {
    using NowPlaying::NowPlaying;
    using NowPlaying::updatePolish;
};
struct TestPanel : QueuePanel {
    using QueuePanel::QueuePanel;
    using QueuePanel::updatePolish;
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

TEST_CASE("the case and disc fill the box together, the disc peeking out", "[now-playing]") {
    SECTION("height-bound: 92 % of the box") {
        const auto boxes = player::caseAndDiscLayout(QSizeF(800, 500));
        CHECK(boxes.jewelCase.height() == Approx(460));
        CHECK(boxes.jewelCase.width() == Approx(460 * 1.136));
        CHECK(boxes.disc.width() == Approx(460 * 0.96));
        CHECK(boxes.disc.height() == Approx(460 * 0.96));
        // The pair is centred; 55 % of the disc shows past the case.
        const double pairW = 460 * 1.136 + 460 * 0.96 * 0.55;
        CHECK(boxes.jewelCase.x() == Approx((800 - pairW) / 2));
        CHECK(boxes.jewelCase.y() == Approx(20));
        CHECK(boxes.disc.right() - boxes.jewelCase.right() == Approx(460 * 0.96 * 0.55));
        CHECK(boxes.disc.center().y() == Approx(250));
    }
    SECTION("width-bound") {
        const auto boxes = player::caseAndDiscLayout(QSizeF(500, 800));
        CHECK(boxes.jewelCase.height() == Approx(500 / (1.136 + 0.55 * 0.96)));
    }
    SECTION("never taller than 520") {
        CHECK(player::caseAndDiscLayout(QSizeF(3000, 2000)).jewelCase.height() == Approx(520));
    }
}

TEST_CASE("the case swaps on a new album, not on a new track", "[now-playing]") {
    Song song{.id = "s1", .title = "One"};
    CHECK(player::caseKey(&song) == "s1");
    song.albumId = "a1";
    CHECK(player::caseKey(&song) == "a1");
    CHECK(player::caseKey(nullptr).isEmpty());
}

TEST_CASE("Now Playing shows the playing song's case with its disc spinning", "[now-playing]") {
    Fixture f;
    f.fake.s = albumsQueue(1);
    TestNowPlaying np(f.ui, f.fake, &f.root);
    np.setSize(QSizeF(1280, 820));
    np.updatePolish();

    player::CaseAndDisc* art = np.caseAndDisc();
    REQUIRE(art != nullptr);
    CHECK(art->parentItem() == np.artSlot());
    CHECK(art->size() == np.artSlot()->size());
    CHECK(art->jewelCase()->isVisible());
    CHECK(art->jewelCase()->cover() == "cover-a0");
    CHECK(art->jewelCase()->yaw() == 14);
    CHECK(art->disc()->cover() == "cover-a0");
    CHECK(art->disc()->spinning());

    SECTION("pausing stops the disc") {
        auto paused = albumsQueue(1, false);
        f.fake.set(paused);
        CHECK_FALSE(art->disc()->spinning());
    }
    SECTION("the next track on the same album keeps the case") {
        f.fake.set(albumsQueue(2));
        CHECK(np.caseAndDisc() == art);
        CHECK(np.leavingCase() == nullptr);
    }
    SECTION("a new album slides a new case in and the old one out") {
        f.fake.set(albumsQueue(3));
        CHECK(np.caseAndDisc() != art);
        CHECK(np.leavingCase() == art);
        CHECK(np.caseAndDisc()->jewelCase()->cover() == "cover-a1");
        CHECK(np.caseAndDisc()->disc()->spinning());
    }
    SECTION("nothing playing leaves the bare disc") {
        f.fake.set(services::PlayerState{});
        CHECK_FALSE(np.caseAndDisc()->jewelCase()->isVisible());
        CHECK(np.caseAndDisc()->disc()->isVisible());
    }
    SECTION("both layouts show it") {
        np.setLayout(NowPlayingLayout::Spread);
        np.updatePolish();
        CHECK(np.caseAndDisc()->size() == np.artSlot()->size());
        CHECK(np.artSlot()->height() > 0);
    }
}

TEST_CASE("Spread shows Up next as glass tiles", "[queue]") {
    Fixture f;
    f.fake.s = albumsQueue(1);

    SECTION("the queue panel spaces its tiles 8 px apart") {
        TestPanel panel(f.ui, f.fake, false, &f.root);
        panel.setSize(QSizeF(340, 700));
        panel.setTiles(true);
        panel.updatePolish();
        VirtualList* list = panel.list();
        list->relayout();
        auto* first = static_cast<QueueRow*>(list->itemAt(0));
        auto* second = static_cast<QueueRow*>(list->itemAt(1));
        REQUIRE(first != nullptr);
        REQUIRE(second != nullptr);
        CHECK(first->tile());
        CHECK(first->height() == QueueRow::TILE_HEIGHT);
        CHECK(second->y() - first->y() == QueueRow::TILE_HEIGHT + 8);

        panel.setTiles(false);
        list->relayout();
        CHECK_FALSE(first->tile());
        CHECK(static_cast<QueueRow*>(list->itemAt(1))->y() - static_cast<QueueRow*>(list->itemAt(0))->y() ==
              QueueRow::HEIGHT);
    }
    SECTION("Now Playing turns them on for Spread only") {
        TestNowPlaying np(f.ui, f.fake, &f.root);
        CHECK_FALSE(np.queue()->tiles());
        np.setLayout(NowPlayingLayout::Spread);
        CHECK(np.queue()->tiles());
        np.setLayout(NowPlayingLayout::Card);
        CHECK_FALSE(np.queue()->tiles());
    }
}
