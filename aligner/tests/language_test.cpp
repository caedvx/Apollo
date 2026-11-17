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

TEST_CASE("language: Cyrillic is Russian, plain Latin is English, the rest unsupported", "[aligner][language]") {
    REQUIRE(detectLanguage(lyrics({"Я сошла с ума", "Мне нужен только ты (oh)"})) == "ru");
    REQUIRE(detectLanguage(lyrics({"Never mind, I'll find someone like you", ""})) == "en");
    REQUIRE_FALSE(detectLanguage(
        lyrics({"Corazón, canción, ¿qué más quieres? Añoranza y dolor", "Más allá del mar, está tu sonrisa"})));
    REQUIRE_FALSE(detectLanguage(lyrics({"123 ...", ""})));
    REQUIRE_FALSE(detectLanguage(lyrics({"Je ne regrette rien, élève très été à côté"})));
}
