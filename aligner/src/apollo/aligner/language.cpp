// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/language.hpp"

#include <QChar>
#include <QString>

#include <array>
#include <string_view>

namespace apollo::aligner {

namespace {

// Short words that make up a large part of any English text and are rare in other languages written in plain
// Latin letters. Ambiguous ones ("a", "i", "in", "me", "no", "so", "he") are left out: Swedish, Spanish and
// Hawaiian use them too.
constexpr std::array FUNCTION_WORDS = std::to_array<std::u16string_view>({
    u"the",    u"and",     u"you",     u"your",   u"yours",   u"that",  u"this",  u"these", u"those",   u"with",
    u"what",   u"when",    u"where",   u"who",    u"how",     u"why",   u"which", u"for",   u"are",     u"was",
    u"were",   u"is",      u"it",      u"its",    u"it's",    u"of",    u"to",    u"my",    u"mine",    u"we",
    u"they",   u"them",    u"their",   u"our",    u"ours",    u"us",    u"be",    u"been",  u"being",   u"have",
    u"has",    u"had",     u"having",  u"not",    u"don't",   u"doesn't", u"didn't", u"can't", u"won't", u"i'm",
    u"i've",   u"i'll",    u"i'd",     u"you're", u"you've",  u"you'll", u"we're", u"they're", u"that's", u"there's",
    u"he's",   u"she's",   u"what's",  u"let's",  u"will",    u"would", u"could", u"should", u"can",    u"just",
    u"like",   u"from",    u"about",   u"into",   u"over",    u"out",   u"up",    u"down",  u"there",   u"here",
    u"all",    u"some",    u"any",     u"more",   u"than",    u"then",  u"too",   u"only",  u"if",      u"but",
    u"or",     u"as",      u"at",      u"by",     u"she",     u"her",   u"his",   u"him",   u"got",     u"get",
    u"gonna",  u"wanna",   u"know",    u"want",   u"never",   u"ever",  u"every", u"everything", u"nothing",
    u"something", u"always",
});

constexpr double MIN_CYRILLIC = 0.6;
constexpr double MAX_FOREIGN_LETTERS = 0.02;
constexpr double MIN_FUNCTION_WORDS = 0.15;

bool apostrophe(QChar c) { return c == u'\'' || c == u'’'; }

struct WordCount {
    int words = 0;
    int functionWords = 0;
};

// Words are runs of letters, joined across an apostrophe that has letters on both sides ("don't").
void countWords(const QString& text, WordCount& count) {
    QString word;
    const auto finish = [&] {
        if (word.isEmpty()) return;
        ++count.words;
        const std::u16string_view view(reinterpret_cast<const char16_t*>(word.utf16()),
                                       static_cast<std::size_t>(word.size()));
        for (const std::u16string_view known : FUNCTION_WORDS) {
            if (view == known) {
                ++count.functionWords;
                break;
            }
        }
        word.clear();
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c.isLetter()) {
            word += c.toLower();
        } else if (apostrophe(c) && !word.isEmpty() && i + 1 < text.size() && text[i + 1].isLetter()) {
            word += u'\'';
        } else {
            finish();
        }
    }
    finish();
}

}  // namespace

std::optional<std::string> detectLanguage(const Lyrics& lyrics) {
    int letters = 0;
    int cyrillic = 0;
    int ascii = 0;
    WordCount count;
    for (const LyricLine& line : lyrics.lines) {
        const QString text = QString::fromStdString(line.text);
        // UTF-16 units: a letter outside the Basic Multilingual Plane is a surrogate pair and counts as none.
        for (const QChar c : text) {
            if (!c.isLetter()) continue;
            ++letters;
            if (c.script() == QChar::Script_Cyrillic) ++cyrillic;
            else if ((c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z')) ++ascii;
        }
        countWords(text, count);
    }
    if (letters == 0) return std::nullopt;
    if (cyrillic >= letters * MIN_CYRILLIC) return "ru";
    if (letters - ascii > letters * MAX_FOREIGN_LETTERS) return std::nullopt;
    if (count.functionWords >= count.words * MIN_FUNCTION_WORDS) return "en";
    return std::nullopt;
}

}  // namespace apollo::aligner
