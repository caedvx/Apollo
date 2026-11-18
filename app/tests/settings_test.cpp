// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QImage>
#include <QQuickItem>
#include <QStringList>
#include <string>
#include <vector>

#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/settings/settings_page.hpp"
#include "apollo/ui/settings/settings_rows.hpp"
#include "apollo/ui/settings/settings_source.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo::ui;
using namespace apollo::ui::settings;

namespace {

class NoCovers : public CoverLoader {
public:
    QImage get(const QString&, int) override { return {}; }
};

/// Holds the state the page shows and records what the page asks for.
class FakeSettings : public SettingsSource {
public:
    SettingsState s;
    BrainzSettings b;
    ImportState i;
    std::vector<SettingsState> changes;
    QStringList calls;

    SettingsState state() const override { return s; }
    void change(const SettingsState& next) override {
        changes.push_back(next);
        s = next;
        emit changed();
    }
    void refreshOutput() override { calls << "refreshOutput"; }
    void signOut() override { calls << "signOut"; }
    BrainzSettings brainz() const override { return b; }
    void connectMusicBrainz(const QString& user, const QString& password) override {
        calls << "mb:" + user + ":" + password;
    }
    void disconnectMusicBrainz() override { calls << "mbDisconnect"; }
    void setMusicBrainzOn(bool on) override { calls << QStringLiteral("mbOn:%1").arg(on); }
    void connectListenBrainz(const QString& token) override { calls << "lb:" + token; }
    void disconnectListenBrainz() override { calls << "lbDisconnect"; }
    void setListenBrainzOn(bool on) override { calls << QStringLiteral("lbOn:%1").arg(on); }
    void syncAll() override { calls << "syncAll"; }
    ImportState importState() const override { return i; }
    void importFromLegacy() override { calls << "import"; }

    void set(const BrainzSettings& next) {
        b = next;
        emit changed();
    }
};

struct Fixture {
    GlassPrefs prefs;
    NoCovers covers;
    QQuickItem root;
    QQuickItem* art = new QQuickItem(&root);
    QQuickItem* host = new QQuickItem(&root);
    Backdrop backdrop{art, host};
    UiContext ui{prefs, covers, backdrop, backdrop};
    FakeSettings source;

    Fixture() {
        source.s.serverUrl = "http://nas:4533";
        source.s.user = "Yuru";
        source.s.devices = {{"hw:CARD=USB,DEV=0", "USB DAC"}, {"hw:CARD=PCH,DEV=0", "Onboard"}};
        source.s.device = "hw:CARD=USB,DEV=0";
    }
};

template <class T>
T* find(QQuickItem& page, const QString& name) {
    return page.findChild<T*>(name);
}

}  // namespace

TEST_CASE("WrapText wraps to the width and Stack stacks only visible items", "[settings]") {
    QQuickItem root;
    auto* text = new WrapText(QStringLiteral("one two three four five six seven eight nine ten"), type::detail(),
                              colors::OnBgMuted, &root);
    const double oneLine = text->implicitHeight();
    text->setWidth(40);
    CHECK(text->implicitHeight() > 2 * oneLine);
    CHECK(text->heightFor(10000) == oneLine);

    Stack stack(&root);
    auto* a = new QQuickItem;
    a->setImplicitHeight(10);
    auto* b = new QQuickItem;
    b->setImplicitHeight(20);
    stack.setWidth(300);
    stack.add(a, 5, 1);
    stack.add(b, 2, 0);
    CHECK(stack.implicitHeight() == 5 + 10 + 1 + 2 + 20);
    CHECK(b->y() == 18);
    CHECK(a->width() == 300);
    a->setVisible(false);
    CHECK(stack.implicitHeight() == 22);
    CHECK(b->y() == 2);
}

TEST_CASE("output: bit-perfect explains itself, offers interfaces only in exclusive mode, shows warnings", "[settings]") {
    Fixture f;
    SettingsPage page(f.ui, f.source, &f.root);
    page.setSize(QSizeF(1000, 700));
    CHECK(f.source.calls.contains("refreshOutput"));

    auto* bitPerfect = find<ToggleRow>(page, "bitPerfect");
    REQUIRE(bitPerfect);
    CHECK(bitPerfect->on());
    CHECK(bitPerfect->detail().startsWith("Apollo takes the interface from PipeWire"));
    auto* usb = find<ChoiceRow>(page, "device:hw:CARD=USB,DEV=0");
    auto* onboard = find<ChoiceRow>(page, "device:hw:CARD=PCH,DEV=0");
    REQUIRE(usb);
    REQUIRE(onboard);
    CHECK(usb->selected());
    CHECK(onboard->isVisible());

    emit onboard->clicked();
    REQUIRE(f.source.changes.size() == 1);
    CHECK(f.source.changes.back().device == "hw:CARD=PCH,DEV=0");
    CHECK(onboard->selected());
    CHECK_FALSE(usb->selected());

    // Shared: the other explanation, no interface list, PipeWire's warnings.
    emit bitPerfect->clicked();
    CHECK_FALSE(f.source.changes.back().exclusive);
    CHECK(bitPerfect->detail().startsWith("Shared through PipeWire"));
    CHECK_FALSE(onboard->isVisible());
    f.source.s.warnings = {"System volume is 80%"};
    emit f.source.changed();
    bool warned = false;
    for (auto* t : page.findChildren<WrapText*>()) {
        if (t->text() == "System volume is 80%" && t->isVisible()) warned = true;
    }
    CHECK(warned);
}

TEST_CASE("playback and appearance edits go back through the source", "[settings]") {
    Fixture f;
    SettingsPage page(f.ui, f.source, &f.root);
    page.setSize(QSizeF(1000, 700));

    emit find<ToggleRow>(page, "continuousPlay")->clicked();
    CHECK_FALSE(f.source.s.continuousPlay);
    emit find<ToggleRow>(page, "randomFallback")->clicked();
    CHECK_FALSE(f.source.s.randomFallback);
    emit find<ToggleRow>(page, "reduceMotion")->clicked();
    CHECK(f.source.s.reduceMotion);

    emit find<SegmentRow>(page, "glassStyle")->findChild<Segmented*>()->selected(2);
    CHECK(f.source.s.glass == GlassStyle::Liquid);
    emit find<SegmentRow>(page, "shellLayout")->findChild<Segmented*>()->selected(1);
    CHECK(f.source.s.shell == ShellLayout::Islands);
    emit find<SegmentRow>(page, "nowPlayingLayout")->findChild<Segmented*>()->selected(1);
    CHECK(f.source.s.nowPlaying == NowPlayingLayout::Spread);
    CHECK(find<SegmentRow>(page, "glassStyle")->selected() == 2);
    CHECK(f.source.changes.size() == 6);
}

TEST_CASE("sync: forms until connected, then switches, Sync all and the status", "[settings]") {
    Fixture f;
    SettingsPage page(f.ui, f.source, &f.root);
    page.setSize(QSizeF(1000, 700));

    auto* mbOn = find<ToggleRow>(page, "mbOn");
    auto* user = find<TextField>(page, "mbUser");
    auto* password = find<TextField>(page, "mbPassword");
    auto* syncAll = find<PillButton>(page, "syncAll");
    REQUIRE(mbOn);
    REQUIRE(user);
    REQUIRE(syncAll);
    CHECK_FALSE(mbOn->isVisible());
    CHECK(user->isVisible());
    CHECK_FALSE(syncAll->isVisible());

    // A blank user is ignored; the user is trimmed, the password is not.
    password->setText(" pw ");
    emit find<PillButton>(page, "mbConnect")->clicked();
    CHECK(f.source.calls.filter("mb:").isEmpty());
    user->setText("  me ");
    emit find<PillButton>(page, "mbConnect")->clicked();
    CHECK(f.source.calls.contains("mb:me: pw "));
    find<TextField>(page, "lbToken")->setText(" tok ");
    emit find<PillButton>(page, "lbConnect")->clicked();
    CHECK(f.source.calls.contains("lb:tok"));

    f.source.set(BrainzSettings{.musicBrainzUser = "me", .status = "Connected to MusicBrainz as me"});
    CHECK(mbOn->isVisible());
    CHECK(mbOn->detail() == "Signed in as me. Album and song ratings go to MusicBrainz as you set them.");
    CHECK_FALSE(user->isVisible());
    CHECK(user->text().isEmpty());
    CHECK(syncAll->isVisible());
    CHECK(find<WrapText>(page, "brainzStatus")->text() == "Connected to MusicBrainz as me");

    emit syncAll->clicked();
    CHECK(f.source.calls.contains("syncAll"));
    f.source.set(BrainzSettings{.musicBrainzUser = "me", .status = "Syncing… Albums: 3", .busy = true});
    f.source.calls.clear();
    emit syncAll->clicked();
    CHECK_FALSE(f.source.calls.contains("syncAll"));

    // Switched off, with ListenBrainz not connected: nothing to sync.
    f.source.set(BrainzSettings{.musicBrainzUser = "me", .musicBrainzOn = false});
    CHECK_FALSE(syncAll->isVisible());
    emit mbOn->clicked();
    CHECK(f.source.calls.contains("mbOn:1"));
    emit find<TextLink>(page, "mbDisconnect")->clicked();
    CHECK(f.source.calls.contains("mbDisconnect"));
}

TEST_CASE("server: who is signed in, sign out, and the import from the old app", "[settings]") {
    Fixture f;
    SettingsPage page(f.ui, f.source, &f.root);
    page.setSize(QSizeF(1000, 700));

    emit find<PillButton>(page, "signOut")->clicked();
    CHECK(f.source.calls.contains("signOut"));
    emit find<PillButton>(page, "import")->clicked();
    CHECK(f.source.calls.contains("import"));
    auto* status = find<WrapText>(page, "importStatus");
    CHECK_FALSE(status->isVisible());
    f.source.i = ImportState{.status = "Imported config.json, eq (2 files)"};
    emit f.source.changed();
    CHECK(status->isVisible());
    CHECK(status->text() == "Imported config.json, eq (2 files)");
    CHECK(find<Text>(page, "about"));
}

TEST_CASE("the page column is at most 720 wide and scrolls", "[settings]") {
    Fixture f;
    SettingsPage page(f.ui, f.source, &f.root);
    page.setSize(QSizeF(1400, 500));
    auto* column = page.scroll()->content()->childItems().front();
    CHECK(column->width() == 720);
    CHECK(page.scroll()->contentHeight() > 500);
    CHECK(page.scroll()->maxOffset() > 0);
    CHECK(page.pageKey(Qt::Key_End));
}

TEST_CASE("Now Playing layout names", "[settings]") {
    CHECK(parseNowPlayingLayout("Spread") == NowPlayingLayout::Spread);
    CHECK(parseNowPlayingLayout("bogus") == NowPlayingLayout::Card);
    CHECK(std::string(nowPlayingLayoutName(NowPlayingLayout::Spread)) == "Spread");
}
