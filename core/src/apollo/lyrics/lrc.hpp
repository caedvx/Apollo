// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <string_view>

#include "apollo/lyrics/lyrics.hpp"

namespace apollo::lrc {

/// Parses LRC text, including enhanced <mm:ss.xx> word tags. Lines without a stamp are dropped.
Lyrics parse(std::string_view text);

Lyrics plain(std::string_view text);

}  // namespace apollo::lrc
