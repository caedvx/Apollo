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

# pocketfft (the C++ header-only branch) does the FFTs of the vocal separator's spectrograms; pinned like httplib.
FetchContent_Declare(pocketfft
  URL https://github.com/mreineck/pocketfft/archive/4d865cba24359b05b37da4e75aee24498c3b78e7.tar.gz
  URL_HASH SHA256=db236e44b1020dd0b415e5040ce10d8be604fefb7ce83ec0b32bc0f78975aa2f
  SOURCE_SUBDIR header-only)
FetchContent_MakeAvailable(pocketfft)
add_library(apollo_pocketfft INTERFACE)
target_include_directories(apollo_pocketfft SYSTEM INTERFACE ${pocketfft_SOURCE_DIR})
# One transform at a time is enough here, and it keeps pocketfft from starting its own thread pool.
target_compile_definitions(apollo_pocketfft INTERFACE POCKETFFT_NO_MULTITHREADING)

pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libswresample libavutil)

# ONNX Runtime from the system package (onnxruntime or onnxruntime-cuda): headers in include/onnxruntime.
find_path(ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h PATH_SUFFIXES onnxruntime)
find_library(ONNXRUNTIME_LIBRARY onnxruntime)
if(NOT ONNXRUNTIME_INCLUDE_DIR OR NOT ONNXRUNTIME_LIBRARY)
  message(FATAL_ERROR "ONNX Runtime not found: install onnxruntime-cuda (or onnxruntime for CPU only)")
endif()
add_library(apollo_onnxruntime INTERFACE)
target_include_directories(apollo_onnxruntime SYSTEM INTERFACE ${ONNXRUNTIME_INCLUDE_DIR})
target_link_libraries(apollo_onnxruntime INTERFACE ${ONNXRUNTIME_LIBRARY})

file(GLOB aligner_sources CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_SOURCE_DIR}/src/apollo/aligner/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/apollo/aligner/*.hpp)
add_library(apollo_aligner STATIC ${aligner_sources})
target_include_directories(apollo_aligner PUBLIC src)
target_link_libraries(apollo_aligner
  PUBLIC apollo_core apollo_services_exec apollo_services_net apollo_services_config apollo_services_lyrics
         apollo_services_subsonic Qt6::Core
  PRIVATE apollo_services_output apollo_httplib apollo_pocketfft apollo_onnxruntime PkgConfig::FFMPEG ${CMAKE_DL_LIBS})

add_executable(apollo-aligner tools/aligner_main.cpp)
target_link_libraries(apollo-aligner PRIVATE apollo_aligner)

file(GLOB aligner_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
add_executable(apollo_aligner_tests ${aligner_tests})
target_link_libraries(apollo_aligner_tests PRIVATE apollo_aligner apollo_services_test_support)
target_compile_definitions(apollo_aligner_tests PRIVATE APOLLO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
catch_discover_tests(apollo_aligner_tests)
