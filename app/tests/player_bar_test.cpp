// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QQuickItem>
#include <algorithm>
#include <cstdlib>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/art/cover_loader.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/player/playback_clock.hpp"
#include "apollo/ui/player/player_bar.hpp"
#include "apollo/ui/player/player_text.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

using namespace apollo;
using namespace apollo::ui;
using namespace apollo::ui::player;

TEST_CASE("times are m:ss and never negative", "[player]") {
    REQUIRE(formatTime(0) == "0:00");
    REQUIRE(formatTime(999) == "0:00");
    REQUIRE(formatTime(61'000) == "1:01");
    REQUIRE(formatTime(259'500) == "4:19");
    REQUIRE(formatTime(3'600'000) == "60:00");
    REQUIRE(formatTime(-5'000) == "0:00");
}

TEST_CASE("rates are whole kHz or truncated tenths", "[player]") {
    REQUIRE(formatRate(48000) == "48 kHz");
    REQUIRE(formatRate(44100) == "44.1 kHz");
    REQUIRE(formatRate(88200) == "88.2 kHz");
    REQUIRE(formatRate(22050) == "22.0 kHz");
    REQUIRE(formatRate(176400) == "176.4 kHz");
}

TEST_CASE("the audio path badge follows the old app's order of rules", "[player]") {
    services::AudioPath p;
    p.fileRate = 44100;
    p.deviceRate = 44100;
    p.fileBits = 16;
    REQUIRE(audioPathLabel(std::nullopt) == std::nullopt);
    REQUIRE(audioPathLabel(p) == "Bit-perfect · 44.1 kHz / 16-bit");
    p.fileBits.reset();
    REQUIRE(audioPathLabel(p) == "Bit-perfect · 44.1 kHz");
    REQUIRE(audioPathLabel(p, 80) == "Exact rate · 44.1 kHz · volume 80%");
    p.deviceRate = 48000;
    REQUIRE(audioPathLabel(p, 80) == "Resampled · 44.1 kHz → 48 kHz");
    p.eqOn = true;
    REQUIRE(audioPathLabel(p) == "EQ on, not bit-perfect");
    p.eqOn = false;
    p.deviceRate.reset();
    REQUIRE(audioPathLabel(p) == std::nullopt);
    // EQ wins even before the rates are known.
    p.fileRate.reset();
    p.eqOn = true;
    REQUIRE(audioPathLabel(p) == "EQ on, not bit-perfect");
}

TEST_CASE("volume icon and mute", "[player]") {
    REQUIRE(volumeIcon(0) == "volume_off");
    REQUIRE(volumeIcon(49) == "volume_down");
    REQUIRE(volumeIcon(50) == "volume_up");
    REQUIRE(muteTarget(70, 70) == 0);
    REQUIRE(muteTarget(0, 70) == 70);
    REQUIRE(muteTarget(0, 3) == 10);
}

TEST_CASE("seek maths", "[player]") {
    REQUIRE(seekMs(0.5, 200'000) == 100'000);
    REQUIRE(seekMs(1, 0) == 1);
    REQUIRE(seekFraction(50'000, 200'000) == Catch::Approx(0.25));
    REQUIRE(seekFraction(300'000, 200'000) == 1);
    REQUIRE(seekFraction(-1, 200'000) == 0);
    REQUIRE(seekFraction(10, 0) == 1);
}

TEST_CASE("the playback clock runs between reports and eases small corrections", "[player]") {
    PlaybackClock clock;
    clock.report(10'000, true);
    REQUIRE(clock.position() == 10'000);
    clock.advance(16);
    REQUIRE(clock.position() == 10'016);

    SECTION("a report a little ahead is eased in, not jumped to") {
        clock.report(10'116, true);  // 100 ms ahead of the clock
        clock.advance(16);
        // 16 ms of time plus 15 % of the 100 ms drift.
        REQUIRE(clock.position() == 10'016 + 16 + 15);
        for (int i = 0; i < 60; ++i) clock.advance(16);
        // Rounding leaves the last few ms of drift (15 % of 3 rounds to 0), as in the old app.
        REQUIRE(std::llabs(clock.position() - (10'116 + 61 * 16)) <= 3);
    }
    SECTION("a report behind never runs the clock backwards") {
        clock.report(9'916, true);  // 100 ms behind
        const auto before = clock.position();
        clock.advance(10);
        // The correction is capped at -dt: the clock stands still at worst.
        REQUIRE(clock.position() == before);
        for (int i = 0; i < 60; ++i) {
            const auto p = clock.position();
            clock.advance(16);
            REQUIRE(clock.position() >= p);
        }
        REQUIRE(std::llabs(clock.position() - (9'916 + 10 + 60 * 16)) <= 3);
    }
    SECTION("a far report is a seek and is taken at once") {
        clock.report(60'000, true);
        REQUIRE(clock.position() == 60'000);
    }
    SECTION("pausing snaps to the report and stops the clock") {
        clock.report(10'100, false);
        REQUIRE(clock.position() == 10'100);
        clock.advance(500);
        REQUIRE(clock.position() == 10'100);
    }
    SECTION("the same report again changes nothing") {
        clock.report(10'000, true);
        clock.advance(16);
        REQUIRE(clock.position() == 10'032);
    }
}

namespace {

class FakePlayer : public services::PlayerActions {
public:
    services::PlayerState s;
    std::int64_t seekedTo = -1;
    int volumeSet = -1;
    int mixes = 0;
    services::PlayerState state() const override { return s; }
    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override { ++mixes; }
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override {}
    void next() override {}
    void previous() override {}
    void seek(std::int64_t ms) override { seekedTo = ms; }
    void jumpTo(int) override {}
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

services::PlayerState playing() {
    services::PlayerState s;
    Song song;
    song.id = "s1";
    song.title = "Come Together";
    song.artist = "The Beatles";
    s.queue = {song};
    s.index = 0;
    s.playing = true;
    s.positionMs = 30'000;
    s.durationMs = 259'000;
    services::AudioPath path;
    path.fileRate = 44100;
    path.deviceRate = 44100;
    path.fileBits = 16;
    s.path = path;
    return s;
}

bool showsText(QQuickItem* root, const QString& text) {
    const auto texts = root->findChildren<Text*>();
    return std::ranges::any_of(texts, [&](Text* t) { return t->isVisible() && t->text() == text; });
}

}  // namespace

TEST_CASE("the player bar follows the player", "[player]") {
    QQuickItem root;
    GlassPrefs prefs;
    NoCovers covers;
    Backdrop backdrop(&root, &root);
    UiContext ui{prefs, covers, backdrop, backdrop};
    FakePlayer fake;
    PlayerBar bar(ui, fake, &root);
    bar.setSize(QSizeF(1240, 84));

    REQUIRE(showsText(&bar, "Nothing playing"));
    REQUIRE(showsText(&bar, "Pick an album or start a mix"));

    fake.set(playing());
    REQUIRE(showsText(&bar, "Come Together"));
    REQUIRE(showsText(&bar, "The Beatles"));
    REQUIRE(showsText(&bar, "0:30"));
    REQUIRE(showsText(&bar, "4:19"));
    const auto badge = bar.findChildren<Text*>();
    REQUIRE(std::ranges::any_of(badge, [](Text* t) { return t->text() == "Bit-perfect · 44.1 kHz / 16-bit"; }));

    SECTION("dragging the seek bar shows the target, releasing seeks") {
        ThinSlider* seek = bar.findChildren<ThinSlider*>().at(0);
        emit seek->moved(0.5);
        REQUIRE(showsText(&bar, "2:09"));
        REQUIRE(fake.seekedTo == -1);
        emit seek->committed(0.5);
        REQUIRE(fake.seekedTo == 129'500);
    }
    SECTION("the volume slider sets whole percents") {
        ThinSlider* volume = bar.findChildren<ThinSlider*>().at(1);
        emit volume->moved(0.426);
        REQUIRE(fake.volumeSet == 43);
    }
    SECTION("mute remembers the volume it silenced") {
        IconButton* mute = bar.findChildren<IconButton*>().at(3);
        auto s = playing();
        s.volume = 64;
        fake.set(s);
        emit mute->clicked();
        REQUIRE(fake.volumeSet == 0);
        s.volume = 0;
        fake.set(s);
        emit mute->clicked();
        REQUIRE(fake.volumeSet == 64);
    }
    SECTION("Mix this mixes from the current song") {
        Pressable* mix = nullptr;
        for (auto* p : bar.findChildren<Pressable*>(Qt::FindDirectChildrenOnly))
            if (std::string(p->metaObject()->className()) == "apollo::ui::player::MixOrb") mix = p;
        REQUIRE(mix != nullptr);
        emit mix->clicked();
        REQUIRE(fake.mixes == 1);
    }
    SECTION("heart and stars go out as signals") {
        bool starred = false;
        int stars = -1;
        QObject::connect(&bar, &PlayerBar::starToggled, [&](bool on) { starred = on; });
        QObject::connect(&bar, &PlayerBar::rated, [&](int n) { stars = n; });
        emit bar.findChildren<IconButton*>().at(0)->clicked();
        REQUIRE(starred);
        auto starButtons = bar.findChildren<Pressable*>();
        starButtons.removeIf([](Pressable* p) { return std::string(p->metaObject()->className()) != "apollo::ui::Pressable"; });
        REQUIRE(starButtons.size() == 5);
        emit starButtons.at(3)->clicked();
        REQUIRE(stars == 4);
    }
}
