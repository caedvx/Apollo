// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/language.hpp"

#include <QChar>
#include <QString>

namespace apollo::aligner {

std::optional<std::string> detectLanguage(const Lyrics& lyrics) {
    int letters = 0;
    int cyrillic = 0;
    int ascii = 0;
    for (const LyricLine& line : lyrics.lines) {
        // UTF-16 units, as the the old app code counted: a letter outside the BMP is a surrogate pair and counts as none.
        for (const QChar c : QString::fromStdString(line.text)) {
            if (!c.isLetter()) continue;
            ++letters;
            if (c.script() == QChar::Script_Cyrillic) ++cyrillic;
            else if ((c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z')) ++ascii;
        }
    }
    if (letters == 0) return std::nullopt;
    if (cyrillic >= letters * 0.6) return "ru";
    if (ascii >= letters * 0.9) return "en";
    return std::nullopt;
}

}  // namespace apollo::aligner
