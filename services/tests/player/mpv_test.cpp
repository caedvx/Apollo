// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/player/mpv.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <clocale>

#include "player_test_support.hpp"

using namespace apollo::services;
using namespace player_test;

TEST_CASE("Mpv applies command-line style options", "[mpv]") {
    Mpv m({"--idle=yes", "--no-video", "--ao=null", "--volume=42", "--config=no"});
    REQUIRE(m.getProperty("volume").toDouble() == 42.0);
    REQUIRE(m.getProperty("vid") == QVariant(false));
    REQUIRE(m.getProperty("config") == QVariant(false));
}

TEST_CASE("Mpv rejects a bad option with MpvError", "[mpv]") {
    REQUIRE_THROWS_AS(Mpv({"--no-such-option=1"}), MpvError);
}

TEST_CASE("Mpv loadfile answers an entry id and events follow", "[mpv]") {
    Mpv m({"--idle=yes", "--no-video", "--ao=null"});
    std::vector<MpvEvent> events;
    QObject::connect(&m, &Mpv::event, [&](const MpvEvent& e) { events.push_back(e); });
    m.observe(1, "pause");
    auto reply = m.command({"loadfile", tone("mpv1", 2.0, 44100), "append-play"});
    const auto id = reply.toMap().value("playlist_entry_id").toLongLong();
    REQUIRE(id > 0);
    waitFor([&] {
        return std::ranges::any_of(events, [&](const MpvEvent& e) { return e.name == "start-file" && e.entryId == id; });
    });
    waitFor([&] {
        return std::ranges::any_of(events, [](const MpvEvent& e) {
            return e.name == "property-change" && e.property == "pause" && e.data == QVariant(false);
        });
    });
    REQUIRE_THROWS_AS(m.command({"no-such-command"}), MpvError);
}

TEST_CASE("Mpv explains a wrong LC_NUMERIC", "[mpv]") {
    struct RestoreC {
        ~RestoreC() { std::setlocale(LC_NUMERIC, "C"); }
    } restore;
    // C.UTF-8 formats numbers like C but is not "C", which is what libmpv checks for.
    if (std::setlocale(LC_NUMERIC, "C.UTF-8") == nullptr) SKIP("no C.UTF-8 locale");
    REQUIRE_THROWS_WITH(Mpv({"--idle=yes"}), Catch::Matchers::ContainsSubstring("LC_NUMERIC"));
}
