# SPDX-License-Identifier: AGPL-3.0-or-later
add_library(apollo_core STATIC
  src/apollo/error.cpp
  src/apollo/text.cpp
  src/apollo/eq/biquad.cpp
  src/apollo/eq/eq_profile.cpp
  src/apollo/eq/eq_json.cpp
  src/apollo/lyrics/lyrics.cpp
  src/apollo/lyrics/lrc.cpp
  src/apollo/lyrics/lyrics_finder.cpp
  src/apollo/taste/taste_state.cpp
  src/apollo/taste/taste_json.cpp
  src/apollo/taste/taste_sync.cpp
  src/apollo/taste/taste.cpp
  src/apollo/mix/mix_engine.cpp
  src/apollo/mix/continuous_play.cpp
  src/apollo/artists/artist_grouping.cpp
  src/apollo/artists/artist_aliases_json.cpp
  src/apollo/library/album_order.cpp)
target_include_directories(apollo_core PUBLIC src)
target_link_libraries(apollo_core PUBLIC nlohmann_json::nlohmann_json)

add_subdirectory(tests)
