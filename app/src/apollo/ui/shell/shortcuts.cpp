// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/shortcuts.hpp"

namespace apollo::ui {

Shortcut shortcutFor(int key, Qt::KeyboardModifiers modifiers, bool playing) {
    if (modifiers & Qt::ControlModifier) {
        switch (key) {
            case Qt::Key_M: return Shortcut::MixFromCurrent;
            case Qt::Key_L: return Shortcut::ToggleLyrics;
            case Qt::Key_F: return Shortcut::Search;
            case Qt::Key_Up: return Shortcut::VolumeUp;
            case Qt::Key_Down: return Shortcut::VolumeDown;
            default: return Shortcut::Unhandled;
        }
    }
    if ((modifiers & Qt::ShiftModifier) && playing) {
        if (key == Qt::Key_Right) return Shortcut::SeekForward;
        if (key == Qt::Key_Left) return Shortcut::SeekBack;
    }
    switch (key) {
        case Qt::Key_Slash: return Shortcut::Search;
        case Qt::Key_Escape: return Shortcut::Escape;
        case Qt::Key_Space: return Shortcut::TogglePlay;
        default: return Shortcut::None;
    }
}

}  // namespace apollo::ui
