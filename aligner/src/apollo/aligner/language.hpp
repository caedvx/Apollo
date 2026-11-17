// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>

#include "apollo/lyrics/lyrics.hpp"

namespace apollo::aligner {

/// "ru" when at least 60% of the letters are Cyrillic, "en" when at least 90% are plain ASCII a-z, otherwise
/// nullopt: the aligner's models only cover those two, and accented Latin (French, Spanish) aligns badly.
std::optional<std::string> detectLanguage(const Lyrics& lyrics);

}  // namespace apollo::aligner
