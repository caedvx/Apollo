// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <vector>

namespace apollo::ui {

/// Where the app can be. Album, Artist and Playlist carry the id of what they show.
struct Dest {
    enum class Kind { Home, Songs, Playlists, Favourites, Playlist, Search, Artists, Settings, Equalizer, Album, Artist };
    Kind kind = Kind::Home;
    QString id;
    bool operator==(const Dest&) const = default;
};

struct RailItem {
    const char* label;
    Dest::Kind kind;
    const char* icon;
};

/// The top-level destinations in rail order (Settings sits apart, after them).
inline const std::vector<RailItem>& railItems() {
    static const std::vector<RailItem> items{
        {"Home", Dest::Kind::Home, "home"},
        {"Search", Dest::Kind::Search, "search"},
        {"Artists", Dest::Kind::Artists, "person"},
        {"Songs", Dest::Kind::Songs, "music_note"},
        {"Playlists", Dest::Kind::Playlists, "queue_music"},
        {"Favourites", Dest::Kind::Favourites, "favorite"},
        {"Equalizer", Dest::Kind::Equalizer, "equalizer"},
    };
    return items;
}

}  // namespace apollo::ui
