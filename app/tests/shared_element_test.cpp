// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QQuickItem>
#include <functional>
#include <string>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/pages/artist_case_tile.hpp"
#include "apollo/ui/pages/artists_page.hpp"
#include "apollo/ui/player/bar_art.hpp"
#include "apollo/ui/player/now_playing.hpp"
#include "apollo/ui/player/now_playing_case.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/shared_elements.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo;
using namespace apollo::ui;
using Catch::Approx;

namespace {

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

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

struct Ui {
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    QQuickItem* pages = new QQuickItem(&root);
    QQuickItem* chrome = new QQuickItem(&root);
    Backdrop backdrop{pages, chrome};
    UiContext context{prefs, covers, backdrop, backdrop};
};

bool waitFor(const std::function<bool()>& done, int ms) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    return done();
}

QQuickItem* tagged(QQuickItem* parent, const QString& key, QRectF box) {
    auto* item = new QQuickItem(parent);
    item->setPosition(box.topLeft());
    item->setSize(box.size());
    shared::tag(item, key);
    return item;
}

/// Two screens side by side under one window-sized overlay, as the shell has them.
struct Screens {
    GlassPrefs prefs;
    QQuickItem root;
    QQuickItem* from = new QQuickItem(&root);
    QQuickItem* to = new QQuickItem(&root);
    SharedElements* overlay = new SharedElements(prefs, &root);

    Screens() {
        root.setSize(QSizeF(1200, 800));
        overlay->setSize(root.size());
        to->setPosition(QPointF(0, 0));
    }
};

struct TestNowPlaying : NowPlaying {
    using NowPlaying::NowPlaying;
    using NowPlaying::updatePolish;
};

Song song(const char* id, const char* album) {
    return Song{.id = id, .title = "Title", .artist = "Artist", .album = "Album", .albumId = album,
                .coverArt = std::string("cover-") + album, .durationSec = 200};
}

}  // namespace

TEST_CASE("shared tags are found in drawing order, hidden ones skipped", "[shared]") {
    QQuickItem root;
    QQuickItem* a = tagged(&root, "disc-1", QRectF(0, 0, 10, 10));
    auto* group = new QQuickItem(&root);
    QQuickItem* b = tagged(group, "case-2", QRectF(0, 0, 10, 10));
    QQuickItem* hidden = tagged(group, "case-3", QRectF(0, 0, 10, 10));
    hidden->setVisible(false);
    new QQuickItem(&root);  // untagged

    const auto found = shared::find(&root);
    REQUIRE(found.size() == 2);
    CHECK(found[0].key == "disc-1");
    CHECK(found[0].item == a);
    CHECK(found[1].key == "case-2");
    CHECK(found[1].item == b);
    CHECK(shared::keyOf(b) == "case-2");

    shared::tag(b, QString());
    CHECK(shared::keyOf(b).isEmpty());
    CHECK(shared::find(&root).size() == 1);
    CHECK(shared::find(nullptr).empty());
}

TEST_CASE("a flying box moves in a straight line between the two boxes", "[shared]") {
    const QRectF a(100, 100, 50, 50);
    const QRectF b(500, 300, 250, 250);
    CHECK(shared::between(a, b, 0) == a);
    CHECK(shared::between(a, b, 1) == b);
    const QRectF mid = shared::between(a, b, 0.5);
    CHECK(mid.left() == Approx(300));
    CHECK(mid.top() == Approx(200));
    CHECK(mid.width() == Approx(150));
    CHECK(shared::BLEED == 0.3);
}

TEST_CASE("an element flies to its twin on the next screen and lands there", "[shared]") {
    Screens s;
    QQuickItem* card = tagged(s.from, "disc-7", QRectF(100, 400, 150, 150));
    tagged(s.from, "disc-8", QRectF(300, 400, 150, 150));  // no twin: stays behind
    QQuickItem* page = tagged(s.to, "disc-7", QRectF(600, 100, 400, 400));

    s.overlay->carry(s.from, s.to);
    REQUIRE(s.overlay->flying("disc-7"));
    CHECK(s.overlay->keys() == QStringList{"disc-7"});
    CHECK(s.overlay->arriving("disc-7") == page);
    CHECK(s.overlay->box("disc-7") == QRectF(100, 400, 150, 150));
    CHECK(s.overlay->waiting());  // disc-8 still hopes for a twin
    // The originals are hidden by layers, not by touching their own opacity.
    CHECK(card->opacity() == 1);
    CHECK(page->opacity() == 1);

    REQUIRE(waitFor([&] { return s.overlay->box("disc-7").left() > 200; }, 2000));
    REQUIRE(waitFor([&] { return !s.overlay->flying("disc-7"); }, 4000));
    CHECK(s.overlay->keys().isEmpty());
    s.overlay->step();
    CHECK_FALSE(s.overlay->waiting());  // the transition is long over
}

TEST_CASE("an element that shows up late still flies; one that never does is dropped", "[shared]") {
    Screens s;
    tagged(s.from, "case-1", QRectF(100, 100, 100, 88));
    s.overlay->carry(s.from, s.to);
    CHECK_FALSE(s.overlay->flying("case-1"));

    // The page lays out a frame later: an element with no size yet isn't a place to land.
    QQuickItem* late = tagged(s.to, "case-1", QRectF(500, 100, 0, 0));
    s.overlay->step();
    CHECK_FALSE(s.overlay->flying("case-1"));
    late->setSize(QSizeF(400, 176));
    s.overlay->step();
    CHECK(s.overlay->flying("case-1"));

    s.overlay->cancel();
    CHECK(s.overlay->keys().isEmpty());

    Screens never;
    tagged(never.from, "case-1", QRectF(100, 100, 100, 88));
    never.overlay->carry(never.from, never.to);
    REQUIRE(waitFor([&] {
        never.overlay->step();
        return !never.overlay->waiting();
    }, motion::ms(motion::FADE_IN_DELAY + motion::FADE_IN_AFTER) + 1000));
    CHECK(never.overlay->keys().isEmpty());
}

TEST_CASE("going back mid-flight turns the flight round", "[shared]") {
    Screens s;
    tagged(s.from, "disc-7", QRectF(100, 400, 150, 150));
    QQuickItem* page = tagged(s.to, "disc-7", QRectF(600, 100, 400, 400));
    s.overlay->carry(s.from, s.to);
    REQUIRE(waitFor([&] { return s.overlay->box("disc-7").left() > 250; }, 2000));
    const double turnedAt = s.overlay->box("disc-7").left();

    // Back: a new copy of the first screen, its card where the old one was.
    auto* again = new QQuickItem(&s.root);
    QQuickItem* card = tagged(again, "disc-7", QRectF(100, 400, 150, 150));
    s.overlay->carry(s.to, again);
    CHECK(s.overlay->keys() == QStringList{"disc-7"});  // the same flight, not a second one
    CHECK(s.overlay->arriving("disc-7") == card);
    CHECK(s.overlay->box("disc-7").left() >= turnedAt - 1);

    REQUIRE(waitFor([&] { return !s.overlay->flying("disc-7"); }, 4000));
    CHECK(page->opacity() == 1);
}

TEST_CASE("a flight whose page closes is dropped; reduce motion flies nothing", "[shared]") {
    Screens s;
    tagged(s.from, "disc-7", QRectF(100, 400, 150, 150));
    QQuickItem* page = tagged(s.to, "disc-7", QRectF(600, 100, 400, 400));
    s.overlay->carry(s.from, s.to);
    REQUIRE(s.overlay->flying("disc-7"));
    delete page;
    s.overlay->step();
    CHECK_FALSE(s.overlay->flying("disc-7"));

    Screens calm;
    calm.prefs.set(GlassStyle::Balanced, true);
    tagged(calm.from, "disc-7", QRectF(100, 400, 150, 150));
    tagged(calm.to, "disc-7", QRectF(600, 100, 400, 400));
    calm.overlay->carry(calm.from, calm.to);
    CHECK_FALSE(calm.overlay->flying("disc-7"));
    CHECK_FALSE(calm.overlay->waiting());
}

TEST_CASE("an item layer hides its source and draws it at another box", "[shared]") {
    QQuickItem host;
    auto* source = new QQuickItem(&host);
    source->setSize(QSizeF(100, 50));
    {
        ItemLayer layer(source, &host);
        layer.setBleed(0.1);
        layer.place(QRectF(10, 20, 200, 100));
        REQUIRE(layer.view() != nullptr);
        CHECK(layer.source() == source);
        CHECK(layer.view()->parentItem() == &host);
        // The bleed grows with the box: 10 % of 200 × 100 each side.
        CHECK(layer.view()->position() == QPointF(-10, 10));
        CHECK(layer.view()->size() == QSizeF(240, 120));
        CHECK(layer.view()->isVisible());
        // A box of another shape: the picture keeps the source's shape, centred (a wide open case in a tile's box).
        layer.place(QRectF(0, 0, 100, 100));
        CHECK(layer.view()->position() == QPointF(-10, 20));
        CHECK(layer.view()->size() == QSizeF(120, 60));

        ItemLayer hider(source, &host, false);
        CHECK_FALSE(hider.view()->isVisible());
    }
    CHECK(host.childItems().size() == 1);  // the views went with their layers
}

TEST_CASE("cards, tiles, pages and the player bar tag what the old app shares", "[shared]") {
    Ui ui;
    ArtistCard card(ui.context, &ui.root);
    card.setArtist(Artist{.id = "ar1", .name = "Radiohead"});
    CHECK(shared::keyOf(card.disc()) == "disc-ar1");
    card.setArtist(Artist{.id = "ar2", .name = "Portishead"});  // recycled by the grid
    CHECK(shared::keyOf(card.disc()) == "disc-ar2");

    AlbumCaseTile tile(ui.context, &ui.root);
    tile.setAlbum(Album{.id = "al1", .name = "Kid A"});
    CHECK(shared::keyOf(tile.jewelCase()) == "case-al1");

    player::BarArt bar(ui.context, &ui.root);
    CHECK(shared::keyOf(bar.jewelCase()) == "np-case");
    CHECK(shared::keyOf(bar.disc()) == "np-disc");
    const Song s = song("s1", "a1");
    bar.setSong(&s);
    CHECK(bar.disc()->cover() == "cover-a1");
    CHECK(bar.jewelCase()->cover() == "cover-a1");
    // Drawn back to front like Player's Box: the disc under the case.
    CHECK(bar.disc()->position() == QPointF(30, 4));
    CHECK(bar.disc()->size() == QSizeF(46, 46));
    CHECK(bar.jewelCase()->size() == QSizeF(58, 54));
    const auto found = shared::find(&bar);
    REQUIRE(found.size() == 2);
    CHECK(found[0].key == "np-disc");
    CHECK(found[1].key == "np-case");
}

TEST_CASE("the shell carries elements on open and back, not on rail switches", "[shared]") {
    GlassPrefs glass;
    NoCovers covers;
    FakePlayer player;
    QQuickItem window;
    window.setSize(QSizeF(1280, 800));
    AppShell shell(glass, covers, player, ShellLayout::TopBar, &window);
    // Every page shows one disc for its id, at a fixed place: the wall's small, the artist page's big.
    shell.setPageFactory([](const Dest& dest, QQuickItem* parent) {
        auto* page = new PlaceholderPage(destTitle(dest.kind), parent);
        const bool artist = dest.kind == Dest::Kind::Artist;
        tagged(page, QStringLiteral("disc-%1").arg(artist ? dest.id : QStringLiteral("a1")),
               artist ? QRectF(600, 100, 400, 400) : QRectF(100, 400, 150, 150));
        return page;
    });
    shell.root(Dest{Dest::Kind::Artists, {}});

    shell.open(Dest{Dest::Kind::Artist, QStringLiteral("a1")});
    CHECK(shell.shared()->flying("disc-a1"));
    shell.back();
    CHECK(shell.shared()->flying("disc-a1"));  // turned round
    shell.root(Dest{Dest::Kind::Favourites, {}});
    CHECK_FALSE(shell.shared()->flying("disc-a1"));
    CHECK_FALSE(shell.shared()->waiting());
}

TEST_CASE("the player bar's case and disc fly into Now Playing and back", "[shared]") {
    GlassPrefs glass;
    NoCovers covers;
    FakePlayer player;
    player.s.queue = {song("s1", "a1")};
    player.s.index = 0;
    QQuickItem window;
    window.setSize(QSizeF(1280, 800));
    AppShell shell(glass, covers, player, ShellLayout::TopBar, &window);
    player::CaseAndDisc* art = shell.nowPlayingView()->caseAndDisc();
    REQUIRE(art != nullptr);
    // Laid out as a frame would.
    shell.nowPlayingView()->setSize(window.size());
    art->setSize(QSizeF(600, 400));

    shell.setNowPlaying(true);
    CHECK(shell.shared()->keys() == QStringList({"np-disc", "np-case"}));
    CHECK(shell.shared()->arriving("np-case") == art->jewelCase());
    CHECK(shell.shared()->arriving("np-disc") == art->disc());

    shell.setNowPlaying(false);
    REQUIRE(shell.shared()->flying("np-case"));
    CHECK(shell.shared()->arriving("np-case") != art->jewelCase());
    CHECK(shared::keyOf(shell.shared()->arriving("np-case")) == "np-case");

    glass.set(GlassStyle::Balanced, true);
    shell.setNowPlaying(true);
    CHECK(shell.shared()->keys().isEmpty());
}

TEST_CASE("a new album fades the case and disc out and in as one picture each", "[shared][now-playing]") {
    Ui ui;
    player::CaseAndDisc art(ui.context, false, &ui.root);
    art.setSize(QSizeF(600, 400));
    CHECK_FALSE(art.layered());
    art.setFade(0.5);
    CHECK(art.layered());
    art.setFade(1);
    CHECK_FALSE(art.layered());
    art.setOneLayer(true);
    CHECK(art.layered());
    art.setOneLayer(false);
    CHECK_FALSE(art.layered());

    FakePlayer player;
    player.s.queue = {song("s1", "a1"), song("s2", "a2")};
    player.s.index = 0;
    TestNowPlaying np(ui.context, player, &ui.root);
    np.setSize(QSizeF(1280, 820));
    np.updatePolish();
    player::CaseAndDisc* first = np.caseAndDisc();
    services::PlayerState next = player.s;
    next.index = 1;
    player.set(next);
    REQUIRE(np.leavingCase() == first);
    CHECK(first->layered());
    np.updatePolish();
    CHECK(np.caseAndDisc()->layered());
    CHECK(np.caseAndDisc()->fade() < 1);
    // Both pictures are gone once the swap is over.
    REQUIRE(waitFor([&] {
        np.updatePolish();
        return np.leavingCase() == nullptr && !np.caseAndDisc()->layered();
    }, 3000));
}
