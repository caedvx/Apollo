// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <functional>

#include "apollo/ui/context.hpp"
#include "apollo/ui/shell/dest.hpp"

namespace apollo {
class SubsonicApi;
}
namespace apollo::services {
class PlayerActions;
}

namespace apollo::ui {

class AppShell;
class LibraryData;

/// Everything a page may use, handed to each page's constructor by the page registry. Owned by the app; outlives
/// every page.
struct PageEnv {
    UiContext& ui;
    services::PlayerActions& player;
    SubsonicApi& api;
    LibraryData& library;
    /// Opens a page on top of this one (an album, an artist, a playlist).
    std::function<void(Dest)> open;
    std::function<void()> back;
    /// A short message above the player bar.
    std::function<void(QString)> notice;
    /// For AppShell::claimHeader / claimBackdrop; null in demos and tests.
    AppShell* shell = nullptr;
};

}  // namespace apollo::ui
