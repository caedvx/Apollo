// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <string>

namespace apollo::ui {

/// How Now Playing lays out (Player NowPlayingLayout): the controls on a glass card beside a glass side panel, or
/// open, the words and controls straight on the art with no panel glass.
enum class NowPlayingLayout { Card, Spread };

/// Config's `nowPlaying` string: "Spread", anything else is Card.
NowPlayingLayout parseNowPlayingLayout(const std::string& name);
const char* nowPlayingLayoutName(NowPlayingLayout layout);

}  // namespace apollo::ui
