# SPDX-License-Identifier: AGPL-3.0-or-later
include(Catch)

add_executable(apollo_core_tests
  smoke_test.cpp
  eq_test.cpp
  eq_json_test.cpp
  lyrics_test.cpp
  lyrics_finder_test.cpp
  taste_test.cpp
  taste_sync_test.cpp
  mix_engine_test.cpp
  continuous_play_test.cpp
  artist_grouping_test.cpp
  artist_aliases_json_test.cpp
  album_order_test.cpp
  text_test.cpp)
target_link_libraries(apollo_core_tests PRIVATE apollo_core Catch2::Catch2WithMain)
catch_discover_tests(apollo_core_tests)
target_compile_definitions(apollo_core_tests PRIVATE APOLLO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
