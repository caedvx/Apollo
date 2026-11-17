// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <Qt>

namespace apollo::ui {

/// What a key press asks the shell to do (AppShell onKeyEvent).
enum class Shortcut {
    None,        // not a shell key: the page may use it
    Unhandled,   // a Ctrl combination the shell doesn't know: nobody gets it
    MixFromCurrent,
    ToggleLyrics,
    Search,
    VolumeUp,
    VolumeDown,
    SeekForward,
    SeekBack,
    Escape,
    TogglePlay,
};

/// Maps a key press to the shell's action. `playing` is whether a song is loaded (Shift+arrows seek only then).
/// Ctrl+M mix, Ctrl+L lyrics, Ctrl+F or / search, Ctrl+Up/Down volume, Shift+Left/Right seek, Esc, Space.
Shortcut shortcutFor(int key, Qt::KeyboardModifiers modifiers, bool playing);

}  // namespace apollo::ui
