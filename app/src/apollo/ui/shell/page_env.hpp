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
class EqController;
class PlayerActions;
}

namespace apollo::ui {

class AppShell;
class LibraryData;
namespace cd {
class CaseFlight;
}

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
    /// The session's equalizer; null in demos and tests that don't need one.
    services::EqController* eq = nullptr;
    /// The shell's case flight (AppShell::flight): Home launches it, the album page reports its case to it. Null in
    /// demos and tests without a shell.
    cd::CaseFlight* flight = nullptr;
};

}  // namespace apollo::ui
