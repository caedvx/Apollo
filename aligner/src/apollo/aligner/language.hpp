// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>

#include "apollo/lyrics/lyrics.hpp"

namespace apollo::aligner {

/// "ru" when at least 60% of the letters are Cyrillic. "en" when at most 2% of the letters are outside plain
/// a-z and at least 15% of the words are common English function words ("the", "you", "it's"). Otherwise
/// nullopt: the models only cover those two, and other languages (Swedish, French, Spanish) align badly.
std::optional<std::string> detectLanguage(const Lyrics& lyrics);

}  // namespace apollo::aligner
