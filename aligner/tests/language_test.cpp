// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <initializer_list>

#include "apollo/aligner/language.hpp"

using namespace apollo;
using namespace apollo::aligner;

namespace {

Lyrics lyrics(std::initializer_list<const char*> lines) {
    Lyrics l;
    for (const char* text : lines) l.lines.push_back(LyricLine{std::nullopt, text, std::nullopt});
    return l;
}

}  // namespace

TEST_CASE("language: Cyrillic is Russian", "[aligner][language]") {
    REQUIRE(detectLanguage(lyrics({"Я сошла с ума", "Мне нужен только ты (oh)"})) == "ru");
}

TEST_CASE("language: English needs plain letters and English function words", "[aligner][language]") {
    REQUIRE(detectLanguage(lyrics({"Never mind, I'll find someone like you", ""})) == "en");
    REQUIRE(detectLanguage(lyrics({"Hello from the other side", "I must've called a thousand times"})) == "en");
    REQUIRE(detectLanguage(lyrics({"Don’t stop me now, I’m having such a good time"})) == "en");
    // One accented name in a long English text is fine.
    REQUIRE(detectLanguage(lyrics({"Dancing with Beyoncé on the floor and you know that it's the night",
                                   "We were young and we were free and we had all the time in the world",
                                   "Tell me what you want and I will give it all to you tonight"})) == "en");
}

TEST_CASE("language: other Latin-script languages are unsupported", "[aligner][language]") {
    // Swedish, with and without its own letters.
    REQUIRE_FALSE(detectLanguage(lyrics({"Du ser på mig, vännen", "Som om jag gjort något fel"})));
    REQUIRE_FALSE(detectLanguage(lyrics({"Jag har aldrig sett dig sa glad som nu", "och det var bra, min van"})));
    REQUIRE_FALSE(detectLanguage(
        lyrics({"Corazón, canción, ¿qué más quieres? Añoranza y dolor", "Más allá del mar, está tu sonrisa"})));
    REQUIRE_FALSE(detectLanguage(lyrics({"Je ne regrette rien, élève très été à côté"})));
    REQUIRE_FALSE(detectLanguage(lyrics({"Kolea kai piha I aha mai nei", "Kunou mai nei E aha kakou"})));
    // Mostly English with a verse in another script: not plain enough.
    REQUIRE_FALSE(detectLanguage(lyrics({"Writer of my symphony, play with me", "אני לא יודע מה לעשות עם זה"})));
}

TEST_CASE("language: no letters, no language", "[aligner][language]") {
    REQUIRE_FALSE(detectLanguage(lyrics({"123 ...", ""})));
    REQUIRE_FALSE(detectLanguage(lyrics({})));
}
