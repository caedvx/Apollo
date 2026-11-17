// SPDX-License-Identifier: AGPL-3.0-or-later
// Playlist editing, ratings, hearts that agree everywhere, the dialogs, cover descriptions and Search refocus.
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QQuickWindow>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/services/sync/brainz_sync.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/dialog.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/pages/playlist_page.hpp"
#include "apollo/ui/pages/playlists_page.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/player/player_bar.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;

namespace {

bool waitFor(const std::function<bool()>& done) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < 3000) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
}

Song song(const std::string& id) {
    return Song{.id = id, .title = "Song " + id, .artist = "Artist", .album = "Album", .durationSec = 100,
                .musicBrainzId = "mb-" + id};
}

/// Records every write; the writes run on LibraryData's own thread, so the record is locked.
class EditApi : public SubsonicApi {
public:
    std::vector<Playlist> lists{{.id = "p1", .name = "Road trip", .songCount = 4, .durationSec = 400},
                                {.id = "p2", .name = "Late", .songCount = 0}};
    std::vector<Song> tracks{song("a"), song("b"), song("c"), song("d")};
    bool failWrites = false;

    std::vector<std::string> calls() {
        std::lock_guard lock(mutex_);
        return calls_;
    }

    void ping() override {}
    std::vector<Artist> getArtists() override { return {}; }
    ArtistWithAlbums getArtist(const std::string&) override { throw ApiError{"unused"}; }
    std::vector<Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    AlbumWithSongs getAlbum(const std::string& id) override {
        return {Album{.id = id, .name = "Blue", .musicBrainzId = "mb-" + id}, {song("a"), song("b")}};
    }
    Song getSong(const std::string& id) override { return song(id); }
    SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<Song> getSimilarSongs(const std::string&, int) override { return {}; }
    std::vector<Song> getSimilarSongs2(const std::string&, int) override { return {}; }
    std::vector<Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override {}
    std::string streamUrl(const std::string&) override { return ""; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return id; }

    // The writes change the lists as a server would, so a page reloading after an edit sees what it showed.
    std::vector<Playlist> getPlaylists() override {
        std::lock_guard lock(mutex_);
        return lists;
    }
    PlaylistWithSongs getPlaylist(const std::string& id) override {
        std::lock_guard lock(mutex_);
        for (const Playlist& p : lists) {
            if (p.id == id) return {p, id == "p1" ? tracks : std::vector<Song>{}};
        }
        throw ApiError{"no such playlist"};
    }
    void createPlaylist(const std::string& name, const std::vector<std::string>& ids) override {
        record("create " + name + join(ids));
    }
    void replacePlaylistSongs(const std::string& id, const std::vector<std::string>& ids) override {
        record("replace " + id + join(ids));
        std::lock_guard lock(mutex_);
        tracks.clear();
        for (const std::string& songId : ids) tracks.push_back(song(songId));
    }
    void updatePlaylist(const std::string& id, const UpdatePlaylist& u) override {
        std::string line = "update " + id;
        if (u.name) line += " name=" + *u.name;
        if (!u.add.empty()) line += " add" + join(u.add);
        for (int i : u.removeIndexes) line += " remove=" + std::to_string(i);
        record(line);
        std::lock_guard lock(mutex_);
        for (Playlist& p : lists) {
            if (p.id == id && u.name) p.name = *u.name;
        }
        if (id != "p1") return;
        for (int i : u.removeIndexes) tracks.erase(tracks.begin() + i);
        for (const std::string& songId : u.add) tracks.push_back(song(songId));
    }
    void deletePlaylist(const std::string& id) override {
        record("delete " + id);
        std::lock_guard lock(mutex_);
        std::erase_if(lists, [&](const Playlist& p) { return p.id == id; });
    }
    void star(const StarTargets& t) override { record("star" + join(t.songIds) + join(t.albumIds)); }
    void unstar(const StarTargets& t) override { record("unstar" + join(t.songIds) + join(t.albumIds)); }
    void setRating(const std::string& id, int rating) override { record("rate " + id + " " + std::to_string(rating)); }

private:
    static std::string join(const std::vector<std::string>& ids) {
        std::string out;
        for (const std::string& id : ids) out += " " + id;
        return out;
    }
    void record(const std::string& line) {
        if (failWrites) throw ApiError{"server down"};
        std::lock_guard lock(mutex_);
        calls_.push_back(line);
    }

    std::mutex mutex_;
    std::vector<std::string> calls_;
};

class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>& songs, int index) override {
        s.queue = songs;
        s.index = index;
        emit stateChanged();
    }
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t) override {}
    void jumpTo(int) override {}
    void setVolume(int) override {}
};

/// No images; remembers what it was told about covers.
class DescribedCovers : public CoverLoader {
public:
    struct Told {
        QString cover, album, artist;
        bool operator==(const Told&) const = default;
    };
    std::vector<Told> told;
    QImage get(const QString&, int) override { return {}; }
    void describe(const QString& cover, const QString& album, const QString& artist) override {
        told.push_back({cover, album, artist});
    }
};

/// A window that is never shown (dialogs and menus open over a window), and everything a page needs.
struct Fixture {
    EditApi api;
    FakePlayer player;
    services::Executor work{1};
    LibraryData library{api, work, std::chrono::milliseconds{1}};
    GlassPrefs prefs;
    DescribedCovers covers;
    QQuickWindow window;
    QQuickItem* root = window.contentItem();
    QQuickItem* art = new QQuickItem(root);
    QQuickItem* host = new QQuickItem(root);
    Backdrop backdrop{art, host};
    UiContext ui{prefs, covers, backdrop, backdrop};
    int backs = 0;
    std::vector<QString> notices;
    PageEnv env{.ui = ui,
                .player = player,
                .api = api,
                .library = library,
                .open = [](Dest) {},
                .back = [this] { ++backs; },
                .notice = [](QString) {}};

    Fixture() {
        root->setSize(QSizeF(1200, 800));
        QObject::connect(&library, &LibraryData::notice, [this](const QString& text) { notices.push_back(text); });
    }
    // A dialog still open holds glass on the backdrop, which goes before the window does.
    ~Fixture() { qDeleteAll(root->findChildren<Dialog*>()); }

    bool called(const std::string& line) {
        return waitFor([&] {
            const auto calls = api.calls();
            return std::ranges::find(calls, line) != calls.end();
        });
    }
    bool noticed(const QString& text) {
        return waitFor([&] { return std::ranges::find(notices, text) != notices.end(); });
    }
    /// The open dialog. Closed ones fade out first, and nothing drives animations in a window never shown, so they
    /// stay around (closing) until the test ends.
    Dialog* dialog() {
        for (Dialog* d : root->findChildren<Dialog*>()) {
            if (!d->closing()) return d;
        }
        return nullptr;
    }
};

void click(QObject* button) { emit static_cast<Pressable*>(button)->clicked(); }

}  // namespace

TEST_CASE("playlist writes call the server and say what happened, as LibraryOps", "[edit]") {
    Fixture f;
    int changes = 0;
    QObject::connect(&f.library, &LibraryData::changed, [&] { ++changes; });
    const Playlist road = f.api.lists[0];

    f.library.createPlaylist(QStringLiteral("Night"), {"a", "b"});
    REQUIRE(f.called("create Night a b"));
    REQUIRE(f.noticed(QStringLiteral("Created Night")));

    f.library.addToPlaylist(road, {"c"});
    REQUIRE(f.called("update p1 add c"));
    REQUIRE(f.noticed(QStringLiteral("Added to Road trip")));
    f.library.addToPlaylist(road, {"c", "d"});
    REQUIRE(f.noticed(QStringLiteral("Added 2 songs to Road trip")));

    f.library.removeFromPlaylist(road, 2);
    REQUIRE(f.called("update p1 remove=2"));
    f.library.reorderPlaylist(road, {"b", "a"});
    REQUIRE(f.called("replace p1 b a"));
    f.library.renamePlaylist(road, QStringLiteral("Road"));
    REQUIRE(f.called("update p1 name=Road"));

    bool after = false;
    f.library.deletePlaylist(road, nullptr, [&] { after = true; });
    REQUIRE(f.called("delete p1"));
    REQUIRE(f.noticed(QStringLiteral("Deleted Road trip")));
    REQUIRE(after);
    // Every one of them reloaded the pages.
    REQUIRE(changes >= 7);
    // In the order made.
    REQUIRE(f.api.calls() == std::vector<std::string>{"create Night a b", "update p1 add c", "update p1 add c d",
                                                       "update p1 remove=2", "replace p1 b a", "update p1 name=Road",
                                                       "delete p1"});
}

TEST_CASE("a failed playlist write becomes a notice with the reason", "[edit]") {
    Fixture f;
    f.api.failWrites = true;
    const Playlist road = f.api.lists[0];
    f.library.addToPlaylist(road, {"a"});
    REQUIRE(f.noticed(QStringLiteral("Couldn't add to Road trip: server down")));
    f.library.renamePlaylist(road, QStringLiteral("x"));
    REQUIRE(f.noticed(QStringLiteral("Couldn't rename: server down")));
    bool after = false;
    f.library.deletePlaylist(road, nullptr, [&] { after = true; });
    REQUIRE(f.noticed(QStringLiteral("Couldn't delete Road trip: server down")));
    REQUIRE_FALSE(after);
    f.library.rateSong("a", 3);
    REQUIRE(f.noticed(QStringLiteral("Couldn't save rating: server down")));
}

TEST_CASE("ratings and favourites: set at once, saved after, mirrored to the Brainz services", "[edit]") {
    Fixture f;
    std::mutex m;
    std::vector<std::string> pushed;
    auto note = [&](const std::string& line) {
        std::lock_guard lock(m);
        pushed.push_back(line);
    };
    auto sync = std::make_shared<services::BrainzSync>(
        [&](const std::string& id, int n) { note("release " + id + " " + std::to_string(n)); },
        [&](const std::string& id, int n) { note("recording " + id + " " + std::to_string(n)); },
        [&](const std::string& id, bool on) { note(std::string(on ? "love " : "unlove ") + id); });
    f.library.setExternalSync([sync] { return sync; });
    std::vector<QString> marked;
    QObject::connect(&f.library, &LibraryData::marksChanged, [&](const QString& id) { marked.push_back(id); });

    REQUIRE(f.library.ratingOf("a", 2) == 2);
    REQUIRE(f.library.ratingOf("a", std::nullopt) == 0);
    f.library.rateSong("a", 4);
    REQUIRE(f.library.ratingOf("a", 2) == 4);
    f.library.rateAlbum("al1", 5);
    f.library.setStarred(StarTargets{.songIds = {"b"}}, true);
    REQUIRE(f.library.isStarred("b", false));
    REQUIRE(marked == std::vector<QString>{"a", "al1", "b"});

    REQUIRE(f.called("rate a 4"));
    REQUIRE(f.called("rate al1 5"));
    REQUIRE(f.called("star b"));
    auto has = [&](const std::string& line) {
        return waitFor([&] {
            std::lock_guard lock(m);
            return std::ranges::find(pushed, line) != pushed.end();
        });
    };
    REQUIRE(has("recording mb-a 4"));
    REQUIRE(has("release mb-al1 5"));
    REQUIRE(has("love mb-b"));
}

TEST_CASE("song rows: stars and heart write through the library, and rows of one song agree", "[edit]") {
    Fixture f;
    SongRow one(f.ui, f.root);
    SongRow two(f.ui, f.root);
    for (SongRow* row : {&one, &two}) {
        row->setSize(QSizeF(700, SongRow::heightFor(false)));
        row->setSong(song("a"), 1);
        showMarks(f.env, row);
        followMarks(f.env, row);
    }
    auto* stars = one.findChild<player::RatingStars*>();
    REQUIRE(stars);
    REQUIRE_FALSE(stars->isVisible());  // no rating and not hovered

    emit stars->rated(3);
    REQUIRE(one.rating() == 3);
    REQUIRE(two.rating() == 3);
    REQUIRE(stars->isVisible());
    REQUIRE(f.called("rate a 3"));

    emit one.findChild<IconButton*>()->clicked();
    REQUIRE(two.starred());
    REQUIRE(f.called("star a"));

    one.setRatable(false);
    REQUIRE_FALSE(stars->isVisible());
}

TEST_CASE("the player bar's heart and stars follow the library", "[edit]") {
    Fixture f;
    PlayerBar bar(f.ui, f.player, f.root);
    bar.setSize(QSizeF(1240, 84));
    f.player.playQueue({song("a")}, 0);
    bar.setLibrary(&f.library);
    auto* stars = bar.findChild<player::RatingStars*>();
    REQUIRE(stars->rating() == 0);

    // Set from a row: the bar shows it; its heart now unstars.
    f.library.rateSong("a", 5);
    REQUIRE(stars->rating() == 5);
    f.library.setStarred(StarTargets{.songIds = {"a"}}, true);
    bool starred = true;
    QObject::connect(&bar, &PlayerBar::starToggled, [&](bool on) { starred = on; });
    emit bar.findChildren<IconButton*>().at(0)->clicked();
    REQUIRE_FALSE(starred);
}

TEST_CASE("playlist page edits show at once and are saved in order", "[edit]") {
    Fixture f;
    PlaylistPage page(f.env, QStringLiteral("p1"), f.root);
    page.setSize(QSizeF(1200, 800));
    REQUIRE(waitFor([&] { return page.playlist().has_value(); }));
    auto ids = [&] {
        std::vector<std::string> out;
        for (const Song& s : page.playlist()->songs) out.push_back(s.id);
        return out;
    };

    page.move(0, 1);
    REQUIRE(ids() == std::vector<std::string>{"b", "a", "c", "d"});
    page.move(0, -1);  // off the list: nothing
    page.remove(2);
    REQUIRE(ids() == std::vector<std::string>{"b", "a", "d"});
    REQUIRE(page.list()->count() == 3);
    REQUIRE(f.called("replace p1 b a c d"));
    REQUIRE(f.called("update p1 remove=2"));

    // Rename asks for the name in a dialog; Enter or the button confirms, a blank name does nothing.
    click(page.renameButton());
    Dialog* dialog = f.dialog();
    REQUIRE(dialog);
    REQUIRE(dialog->title() == QStringLiteral("Rename playlist"));
    auto* field = dialog->findChild<TextField*>(QStringLiteral("nameField"));
    REQUIRE(field->text() == QStringLiteral("Road trip"));
    field->setText(QStringLiteral("   "));
    click(dialog->findChild<PillButton*>(QStringLiteral("nameConfirm")));
    REQUIRE_FALSE(dialog->closing());
    field->setText(QStringLiteral("  Highway "));
    emit field->submitted();
    REQUIRE(dialog->closing());
    REQUIRE(f.called("update p1 name=Highway"));
    REQUIRE(page.playlist()->playlist.name == "Highway");
    REQUIRE(waitFor([&] { return f.dialog() == nullptr; }));

    // Delete asks first, then deletes and goes back.
    click(page.deleteButton());
    dialog = f.dialog();
    REQUIRE(dialog);
    REQUIRE(f.api.calls().back() != "delete p1");
    click(dialog->findChild<PillButton*>(QStringLiteral("deleteConfirm")));
    REQUIRE(f.called("delete p1"));
    REQUIRE(waitFor([&] { return f.backs == 1; }));
}

TEST_CASE("New playlist on the Playlists page names and creates an empty playlist", "[edit]") {
    Fixture f;
    PlaylistsPage page(f.env, f.root);
    page.setSize(QSizeF(1000, 700));
    click(page.newButton());
    Dialog* dialog = f.dialog();
    REQUIRE(dialog);
    REQUIRE(dialog->title() == QStringLiteral("New playlist"));
    dialog->findChild<TextField*>(QStringLiteral("nameField"))->setText(QStringLiteral("Mix"));
    click(dialog->findChild<PillButton*>(QStringLiteral("nameConfirm")));
    REQUIRE(f.called("create Mix"));
    REQUIRE(f.noticed(QStringLiteral("Created Mix")));
}

TEST_CASE("Add to playlist… from a song or an album menu", "[edit]") {
    Fixture f;
    SongRow row(f.ui, f.root);
    row.setSong(song("c"), 1);

    auto find = [](const std::vector<MenuEntry>& entries, const QString& label) {
        auto it = std::ranges::find_if(entries, [&](const MenuEntry& e) { return e.label == label; });
        REQUIRE(it != entries.end());
        return it->action;
    };
    const auto songEntries = menus::forSong(f.env, row.song(), &row);
    // the old app's order: mix, play next, queue, then the playlist.
    REQUIRE(songEntries[3].label == QStringLiteral("Add to playlist…"));
    find(songEntries, QStringLiteral("Add to playlist…"))();
    Dialog* dialog = f.dialog();
    REQUIRE(dialog);
    REQUIRE(dialog->title() == QStringLiteral("Add to playlist"));
    QObject* choice = nullptr;
    REQUIRE(waitFor([&] { return (choice = dialog->findChild<QObject*>(QStringLiteral("choice:p2"))) != nullptr; }));
    click(choice);
    REQUIRE(f.called("update p2 add c"));
    REQUIRE(f.noticed(QStringLiteral("Added to Late")));
    REQUIRE(waitFor([&] { return f.dialog() == nullptr; }));

    // An album adds all its songs; a new playlist can be made from the dialog too.
    find(menus::forAlbum(f.env, Album{.id = "al1", .name = "Blue"}, &row), QStringLiteral("Add to playlist…"))();
    REQUIRE(waitFor([&] { return f.dialog() != nullptr; }));
    dialog = f.dialog();
    REQUIRE(dialog->title() == QStringLiteral("Add 2 songs to playlist"));
    auto* field = dialog->findChild<TextField*>(QStringLiteral("newPlaylistName"));
    field->setText(QStringLiteral(" Blue songs "));
    emit field->submitted();
    REQUIRE(f.called("create Blue songs a b"));
}

TEST_CASE("covers drawn large are described with their album and artist", "[edit]") {
    Fixture f;
    AlbumTile tile(f.ui, f.root);
    tile.setAlbum(Album{.id = "al1", .name = "Blue", .artist = "Nina", .coverArt = "cv1"});
    tile.setSize(QSizeF(200, AlbumTile::heightFor(200)));
    // 200 px asks for 256: the server's art is enough, nothing to look up.
    REQUIRE(f.covers.told.empty());
    tile.setSize(QSizeF(420, AlbumTile::heightFor(420)));
    REQUIRE(f.covers.told == std::vector<DescribedCovers::Told>{{"cv1", "Blue", "Nina"}});

    // The player bar describes the playing song's cover.
    PlayerBar bar(f.ui, f.player, f.root);
    Song playing = song("a");
    playing.coverArt = "cv2";
    f.player.playQueue({playing}, 0);
    REQUIRE(f.covers.told.back() == DescribedCovers::Told{"cv2", "Album", "Artist"});
}

TEST_CASE("choosing the page already shown asks it to focus its main input", "[edit]") {
    GlassPrefs glass;
    DescribedCovers covers;
    FakePlayer player;
    AppShell shell(glass, covers, player, ShellLayout::TopBar);
    shell.setSize(QSizeF(1280, 820));
    struct CountingPage : Page {
        CountingPage(QQuickItem* parent, int* count) : Page(parent), focused(count) {}
        int* focused;
        void focusPrimary() override { ++*focused; }
    };
    int focused = 0;
    shell.setPageFactory([&](const Dest&, QQuickItem* parent) {
        return new CountingPage(parent, &focused);
    });
    shell.root(Dest{Dest::Kind::Search, {}});
    REQUIRE(focused == 0);
    shell.root(Dest{Dest::Kind::Search, {}});
    REQUIRE(focused == 1);
    shell.root(Dest{Dest::Kind::Home, {}});
    REQUIRE(focused == 1);
}
