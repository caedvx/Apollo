// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace apollo::ui {

class Backdrop;
class CoverLoader;
class GlassPrefs;

/// What every screen and control may need, owned by the shell and passed down by reference.
struct UiContext {
    GlassPrefs& glass;
    CoverLoader& covers;
    /// The art and the pages: what the floating chrome (top bar, player bar, queue) looks through.
    Backdrop& chrome;
    /// The art alone: what glass on the pages themselves (cards, headers) looks through.
    Backdrop& ambient;
};

}  // namespace apollo::ui
