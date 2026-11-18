// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <algorithm>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/cd/case_flight.hpp"
#include "apollo/ui/cd/case_geometry.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/home_page.hpp"
#include "apollo/ui/pages/home_shelf.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;
using Catch::Approx;

namespace {

/// Three albums by two artists, or `many` numbered ones; every album has two songs.
class ShelfApi : public SubsonicApi {
public:
    int many = 0;
    bool down = false;

    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int size, int offset) override {
        if (down) throw ApiError{"no route"};
        if (many > 0) {
            std::vector<Album> page;
            for (int i = offset; i < std::min(many, offset + size); ++i) {
                page.push_back({.id = "m" + std::to_string(i), .name = "Album", .artist = "A", .year = 1900 + i});
            }
            return page;
        }
        if (offset > 0) return {};
        // Chronologically by artist, Zed (1970) comes before Abba (1980).
        return {{.id = "al1", .name = "Double", .artist = "Abba", .artistId = "ar1", .year = 1980},
                {.id = "al2", .name = "Early", .artist = "Zed", .artistId = "ar2", .year = 1970},
                {.id = "al3", .name = "Late", .artist = "Zed", .artistId = "ar2", .year = 1990}};
    }
    AlbumWithSongs getAlbum(const std::string& id) override {
        return {{.id = id, .name = "Double"},
                {Song{.id = "a", .title = "A", .albumId = id}, Song{.id = "b", .title = "B", .albumId = id}}};
    }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
};

class RecordingPlayer : public services::PlayerActions {
public:
    std::vector<std::vector<Song>> queues;

    services::PlayerState state() const override { return {}; }
    void playQueue(const std::vector<Song>& songs, int) override { queues.push_back(songs); }
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t) override {}
    void jumpTo(int) override {}
    void setVolume(int) override {}
};

class BlankCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

bool waitFor(const std::function<bool()>& done, int ms = 2000) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
}

/// Everything Home needs, the shell's case flight included, with the opened destinations recorded.
struct Rig {
    ShelfApi api;
    services::Executor work{2};
    LibraryData library{api, work, std::chrono::milliseconds{0}};
    RecordingPlayer player;
    GlassPrefs prefs;
    BlankCovers covers;
    QQuickItem root;
    Backdrop backdrop{&root, &root};
    UiContext ui{prefs, covers, backdrop, backdrop};
    cd::CaseFlight flight{ui, &root};
    std::vector<Dest> opened;
    PageEnv env{.ui = ui,
                .player = player,
                .api = api,
                .library = library,
                .open = [this](const Dest& dest) { opened.push_back(dest); },
                .back = [] {},
                .notice = [](const QString&) {},
                .flight = &flight};

    Rig() { flight.setSize(QSizeF(1200, 800)); }
};

void ready(HomePage& page) {
    page.setSize(QSizeF(1200, 800));
    REQUIRE(waitFor([&] { return page.state() == HomePage::State::Ready; }));
    page.relayout();
}

}  // namespace

TEST_CASE("home shelf: sized like CdShelf, the case under 460 px, stage and caption centred as one", "[home]") {
    // Height decides: (590 − 110) / (125 · 1.55) px per mm.
    home_shelf::Layout l = home_shelf::layout(QSizeF(1600, 590));
    CHECK(l.unit == Approx(480 / (125 * 1.55)));
    CHECK(l.stageHeight == Approx(480));
    CHECK(l.stageTop == Approx(0).margin(1e-3));
    CHECK(l.captionTop == Approx(480));
    // Width decides: 42 % of it across one case.
    l = home_shelf::layout(QSizeF(500, 900));
    CHECK(l.unit == Approx(500 * 0.42 / 142));
    CHECK(l.stageTop == Approx((900 - 125 * l.unit * 1.55 - 110) / 2));
    // Never taller than 460 px.
    CHECK(home_shelf::layout(QSizeF(4000, 3000)).unit == Approx(460.0 / 125));

    CHECK(home_shelf::edgeFor(1200) == 64);
    CHECK(home_shelf::edgeFor(300) == 50);
    CHECK(cd::edgeFade(0, 1000, 64) == 0);
    CHECK(cd::edgeFade(32, 1000, 64) == Approx(0.5));
    CHECK(cd::edgeFade(500, 1000, 64) == 1);
    CHECK(cd::edgeFade(1000 - 16, 1000, 64) == Approx(0.25));
    CHECK(cd::edgeFade(-5, 1000, 0) == 1);
}

TEST_CASE("home shelf: eight cases either side, farthest first; rounding as the old app's", "[home]") {
    CHECK(home_shelf::roundHalfUp(2.5) == 3);
    CHECK(home_shelf::roundHalfUp(-1.5) == -1);
    CHECK(home_shelf::centreOf(3.4, 10) == 3);
    CHECK(home_shelf::centreOf(12, 10) == 9);
    CHECK(home_shelf::drawOrder(0, 0).empty());

    const std::vector<int> order = home_shelf::drawOrder(10.3, 40);
    CHECK(order.size() == 17);
    CHECK(order.front() == 2);   // 8.3 away
    CHECK(order.back() == 10);   // the facing case lands on top
    CHECK(order[order.size() - 2] == 11);
    CHECK(home_shelf::drawOrder(1, 3) == std::vector<int>{0, 2, 1});
}

TEST_CASE("home shelf: a drag's speed comes from its last 100 ms and flings by 0.16 s of it", "[home]") {
    using home_shelf::Sample;
    // 1000 px/s, with an old sample that must not count.
    const std::vector<Sample> samples{{0, -500}, {300, 0}, {320, 20}, {340, 40}, {360, 60}};
    CHECK(home_shelf::velocity(samples, 365) == Approx(1000));
    // Held still before letting go: no fling.
    CHECK(home_shelf::velocity(samples, 420) == 0);
    CHECK(home_shelf::velocity({{0, 0}}, 0) == 0);
    // Dragging right at 1000 px/s with 100 px per case: 1.6 cases back, rounded.
    CHECK(home_shelf::flingTarget(5, 1000, 100) == 3);
    CHECK(home_shelf::flingTarget(5, 0, 100) == 5);
}

TEST_CASE("home page: the shelf faces the first album; keys step it and Enter flies it to its page", "[home]") {
    Rig rig;
    HomePage page(rig.env, &rig.root);
    ready(page);
    HomeShelf& shelf = *page.shelf();

    REQUIRE(page.albums().size() == 3);
    CHECK(page.albums()[0].id == "al2");
    CHECK(shelf.centre() == 0);
    CHECK(shelf.titleText()->text() == "Early");
    CHECK(shelf.detailText()->text() == "Zed · 1970");
    CHECK(shelf.stage()->cases().size() == 3);
    CHECK(shelf.stage()->cases().back().key == "al2");
    CHECK(shelf.stage()->edgeFade() == 64);
    CHECK(shelf.stage()->width() == 1200);

    CHECK(page.pageKey(Qt::Key_Right));
    CHECK(shelf.target() == 1);
    REQUIRE(waitFor([&] { return shelf.centre() == 1; }));
    CHECK(shelf.titleText()->text() == "Late");
    CHECK(page.pageKey(Qt::Key_Right));
    CHECK(page.pageKey(Qt::Key_Right));
    CHECK(shelf.target() == 2);  // clamped to the last album
    CHECK_FALSE(page.pageKey(Qt::Key_Up));
    REQUIRE(waitFor([&] { return shelf.position() == 2; }, 3000));

    CHECK(page.pageKey(Qt::Key_Return));
    REQUIRE(rig.opened.size() == 1);
    CHECK(rig.opened[0] == Dest{Dest::Kind::Album, QStringLiteral("al1")});
    CHECK(rig.flight.active());
    CHECK(rig.flight.album().id == "al1");

    emit shelf.playButton()->clicked();
    REQUIRE(waitFor([&] { return !rig.player.queues.empty(); }));
    CHECK(rig.player.queues[0].size() == 2);
}

TEST_CASE("home page: the facing album is hearted and rated from the caption, stars right of the heart", "[home]") {
    Rig rig;
    HomePage page(rig.env, &rig.root);
    ready(page);
    HomeShelf& shelf = *page.shelf();
    REQUIRE(shelf.centre() == 0);

    player::RatingStars* stars = shelf.ratingStars();
    REQUIRE(stars);
    CHECK(stars->x() > shelf.heartButton()->x() + shelf.heartButton()->width());
    CHECK(stars->y() + stars->height() / 2 == Catch::Approx(shelf.heartButton()->y() + shelf.heartButton()->height() / 2).margin(1));

    emit stars->rated(4);
    CHECK(rig.library.ratingOf("al2", std::nullopt) == 4);
    CHECK(stars->rating() == 4);
}

TEST_CASE("home page: a click brings a side case round, a click on the facing case opens it", "[home]") {
    Rig rig;
    HomePage page(rig.env, &rig.root);
    ready(page);
    HomeShelf& shelf = *page.shelf();
    const cd::ShelfCamera cam = cd::ShelfCamera::forStage(shelf.stage()->width(), home_shelf::layout(shelf.size()).unit);
    const QPointF stageAt = shelf.stage()->position();

    // The next album's case sits to the right, turned.
    const QRectF side = cam.bounds(cd::CasePose::shelf(1, cam.unit()));
    const QPointF onSide = QPointF(side.center().x(), cam.centre().y()) + stageAt;
    CHECK(shelf.caseAt(onSide) == 1);
    shelf.click(onSide);
    CHECK(shelf.target() == 1);
    CHECK(rig.opened.empty());
    REQUIRE(waitFor([&] { return shelf.position() == 1; }, 3000));

    shelf.click(cam.centre() + stageAt);
    REQUIRE(rig.opened.size() == 1);
    CHECK(rig.opened[0] == Dest{Dest::Kind::Album, QStringLiteral("al3")});
    // The flight leaves from the facing case's slot, in scene coordinates.
    CHECK(shelf.centreSlot() == shelf.stage()->mapRectToScene(cam.bounds(cd::CasePose::shelf(0, cam.unit()))));

    // Nothing to hit off the stage, or between cases far out.
    CHECK(shelf.caseAt(QPointF(5, 5)) == -1);
}

TEST_CASE("home page: wheel notches step; a touchpad's small scrolls follow, then settle on a case", "[home]") {
    Rig rig;
    rig.api.many = 30;
    HomePage page(rig.env, &rig.root);
    ready(page);
    HomeShelf& shelf = *page.shelf();

    shelf.scroll(1);
    CHECK(shelf.target() == 1);
    shelf.scroll(3);
    CHECK(shelf.target() == 4);
    shelf.scroll(-1);
    CHECK(shelf.target() == 3);
    shelf.scroll(0.5);
    CHECK(shelf.target() == Approx(3.3));
    shelf.scroll(0.5);
    CHECK(shelf.target() == Approx(3.6));
    REQUIRE(waitFor([&] { return shelf.target() == 4; }));
    REQUIRE(waitFor([&] { return shelf.position() == 4; }, 3000));
    CHECK(shelf.stage()->cases().size() == 13);  // 0..12 around the facing case
}

TEST_CASE("home page: a case flying home is off the shelf until it lands; moving the shelf ends it", "[home]") {
    Rig rig;
    HomePage page(rig.env, &rig.root);
    ready(page);
    HomeShelf& shelf = *page.shelf();
    auto hidden = [&](const QString& key) {
        for (const cd::StageCase& c : shelf.stage()->cases()) {
            if (c.key == key) return c.hidden;
        }
        return false;
    };

    shelf.openCentre();
    rig.flight.setTarget(QStringLiteral("al2"), QRectF(600, 100, 500, 220));
    CHECK_FALSE(hidden(QStringLiteral("al2")));  // flying out, the shelf keeps its copy under the page
    rig.flight.returnFrom(QStringLiteral("al2"));
    CHECK(rig.flight.active());
    CHECK(hidden(QStringLiteral("al2")));

    shelf.step(1);
    CHECK_FALSE(rig.flight.active());
    CHECK_FALSE(hidden(QStringLiteral("al2")));
}

TEST_CASE("home page: a sort is kept, and so is the album facing you, when you come back", "[home]") {
    Rig rig;
    rig.api.many = 30;
    {
        HomePage page(rig.env, &rig.root);
        ready(page);
        page.shelf()->jumpTo(12);
        CHECK(page.shelf()->centre() == 12);
    }
    {
        HomePage again(rig.env, &rig.root);
        ready(again);
        CHECK(again.shelf()->centre() == 12);
        CHECK(again.shelf()->position() == 12);
        again.setSort(HomeSort::Newest);
        REQUIRE(waitFor([&] { return again.state() == HomePage::State::Ready && again.shelf()->centre() == 0; }));
    }
    HomePage third(rig.env, &rig.root);
    ready(third);
    CHECK(third.sort() == HomeSort::Newest);
    CHECK(third.shelf()->centre() == 0);
}

TEST_CASE("home page: a failed load says so", "[home]") {
    Rig rig;
    rig.api.down = true;
    HomePage page(rig.env, &rig.root);
    REQUIRE(waitFor([&] { return page.state() == HomePage::State::Failed; }));
    CHECK(page.errorText()->text() == "Couldn't load this: no route");
    CHECK_FALSE(page.shelf()->isVisible());
    CHECK_FALSE(page.pageKey(Qt::Key_Return));
    CHECK(rig.opened.empty());
}
