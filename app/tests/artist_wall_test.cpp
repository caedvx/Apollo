// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QQuickItem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/cd/case_geometry.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/artist_case_tile.hpp"
#include "apollo/ui/pages/artist_page.hpp"
#include "apollo/ui/pages/artists_page.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;
using Catch::Approx;

namespace {

/// Two artists with pictures; Nina has three albums.
class WallApi : public SubsonicApi {
public:
    void ping() override {}
    std::vector<Artist> getArtists() override {
        return {{.id = "n1", .name = "Nina Simone", .coverArt = "ar-n1", .albumCount = 3},
                {.id = "m1", .name = "Miles Davis", .coverArt = "ar-m1", .albumCount = 1}};
    }
    ArtistWithAlbums getArtist(const std::string&) override {
        return {{.id = "n1", .name = "Nina Simone", .coverArt = "ar-n1"},
                {{.id = "a1", .name = "Pastel Blues", .artist = "Nina Simone", .coverArt = "al-a1", .year = 1965},
                 {.id = "a2", .name = "Wild Is the Wind", .artist = "Nina Simone", .coverArt = "al-a2", .year = 1966},
                 {.id = "a3", .name = "Little Girl Blue", .artist = "Nina Simone", .coverArt = "al-a3", .year = 1958}}};
    }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string& id) override { return {{.id = id, .name = id}, {}}; }
    Song getSong(const std::string&) override { throw ApiError{"unused"}; }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }
};

class IdlePlayer : public services::PlayerActions {
public:
    services::PlayerState state() const override { return {}; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t) override {}
    void jumpTo(int) override {}
    void setVolume(int) override {}
};

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

struct World {
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    QQuickItem* pages = new QQuickItem(&root);
    QQuickItem* chrome = new QQuickItem(&root);
    Backdrop backdrop{pages, chrome};
    UiContext ui{prefs, covers, backdrop, backdrop};
    WallApi api;
    IdlePlayer player;
    services::Executor work{2};
    LibraryData library{api, work, std::chrono::milliseconds{0}};
    std::vector<Dest> opened;
    PageEnv env{.ui = ui,
                .player = player,
                .api = api,
                .library = library,
                .open = [this](Dest dest) { opened.push_back(dest); },
                .back = [] {},
                .notice = [](QString) {}};
};

bool waitFor(const std::function<bool()>& done) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
}

}  // namespace

TEST_CASE("each artist card is a still disc printed with the artist's picture", "[artists][cd]") {
    World w;
    ArtistsPage page(w.env, &w.root);
    page.setSize(QSizeF(1200, 800));
    page.setChrome(60, 80);
    REQUIRE(waitFor([&] { return !page.loading(); }));
    page.grid()->relayout();

    auto* card = static_cast<ArtistCard*>(page.grid()->itemAt(0));
    REQUIRE(card);
    CHECK(card->artist().name == "Miles Davis");
    cd::Disc* disc = card->disc();
    CHECK(disc->cover() == "ar-m1");
    CHECK_FALSE(disc->spinning());
    CHECK(disc->spin() == nullptr);  // a wall of discs keeps no spins
    // The disc fills the card's width inside 14 px, as a square.
    CHECK(disc->x() == 14);
    CHECK(disc->width() == Approx(card->width() - 28));
    CHECK(disc->height() == disc->width());
}

TEST_CASE("the artist page shows the artist's disc and the albums as cases", "[artists][cd]") {
    World w;
    ArtistPage page(w.env, "n1", &w.root);
    page.setSize(QSizeF(1200, 800));
    page.setChrome(60, 80);
    REQUIRE(waitFor([&] { return !page.loading(); }));

    CHECK(page.disc()->cover() == "ar-n1");
    CHECK_FALSE(page.disc()->spinning());
    CHECK(page.disc()->width() == page.disc()->height());

    // Instant mix keeps the old app's place; Play all follows it.
    CHECK(page.mixButton()->x() < page.playAllButton()->x());
    CHECK(page.mixButton()->y() == page.playAllButton()->y());

    page.grid()->relayout();
    auto* tile = static_cast<AlbumCaseTile*>(page.grid()->itemAt(0));
    REQUIRE(tile);
    CHECK(tile->album().id == "a2");  // newest first
    cd::JewelCase* box = tile->jewelCase();
    CHECK(box->cover() == "al-a2");
    CHECK(box->yaw() == 0);  // facing you until hovered
    CHECK(box->height() == Approx(tile->width() * cd::CASE_H / cd::CASE_W));
    CHECK_FALSE(tile->playButton()->isVisible());

    // Plain open, no case flight from here (as the old app).
    emit tile->clicked();
    REQUIRE(w.opened.size() == 1);
    CHECK(w.opened[0] == Dest{Dest::Kind::Album, "a2"});
}

TEST_CASE("a hovered case turns toward the pointer by up to 7 degrees", "[artists][cd]") {
    CHECK(AlbumCaseTile::tiltFor(0.5) == 0);
    CHECK(AlbumCaseTile::tiltFor(0) == Approx(-7));
    CHECK(AlbumCaseTile::tiltFor(1) == Approx(7));
    CHECK(AlbumCaseTile::tiltFor(0.75) == Approx(3.5));
    CHECK(AlbumCaseTile::tiltFor(2) == Approx(7));  // a pointer past the edge still counts as the edge
    // The tile is the case plus 8 px and two lines of text.
    CHECK(AlbumCaseTile::heightFor(142) > 125 + 8);
}
