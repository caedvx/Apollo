# SPDX-License-Identifier: AGPL-3.0-or-later
# The word-timing aligner service: a library with all the logic, the apollo-aligner program, and its tests.

# cpp-httplib is one header. SOURCE_SUBDIR points at a folder that doesn't exist, so FetchContent only downloads it
# and doesn't run its own CMake (which would look for OpenSSL, zlib and brotli); the target below is all we need.
FetchContent_Declare(httplib
  URL https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.18.3.tar.gz
  URL_HASH SHA256=a0567bcd6c3fe5cef1b329b96245119047f876b49e06cc129a36a7a8dffe173e
  SOURCE_SUBDIR header-only)
FetchContent_MakeAvailable(httplib)
find_package(Threads REQUIRED)
add_library(apollo_httplib INTERFACE)
# SYSTEM: our -Werror flags don't apply to warnings inside someone else's header.
target_include_directories(apollo_httplib SYSTEM INTERFACE ${httplib_SOURCE_DIR})
target_link_libraries(apollo_httplib INTERFACE Threads::Threads)

file(GLOB aligner_sources CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_SOURCE_DIR}/src/apollo/aligner/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/apollo/aligner/*.hpp)
add_library(apollo_aligner STATIC ${aligner_sources})
target_include_directories(apollo_aligner PUBLIC src)
target_link_libraries(apollo_aligner
  PUBLIC apollo_core apollo_services_exec apollo_services_net apollo_services_config apollo_services_lyrics
         apollo_services_subsonic Qt6::Core
  PRIVATE apollo_services_output apollo_httplib)

add_executable(apollo-aligner tools/aligner_main.cpp)
target_link_libraries(apollo-aligner PRIVATE apollo_aligner)

file(GLOB aligner_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
add_executable(apollo_aligner_tests ${aligner_tests})
target_link_libraries(apollo_aligner_tests PRIVATE apollo_aligner apollo_services_test_support)
target_compile_definitions(apollo_aligner_tests PRIVATE APOLLO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
catch_discover_tests(apollo_aligner_tests)
