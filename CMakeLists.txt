# SPDX-License-Identifier: AGPL-3.0-or-later
cmake_minimum_required(VERSION 3.28)
project(apollo LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Packaging. During parity the C++ build installs as apollo so it sits next to the the old app
# the old package package; at switch-over it takes the plain apollo names (docs/packaging.md).
include(GNUInstallDirs)
option(APOLLO_SIDE_BY_SIDE "Install as apollo, next to the the old app the old package package" ON)
if(APOLLO_SIDE_BY_SIDE)
  set(APOLLO_INSTALL_NAME apollo)
else()
  set(APOLLO_INSTALL_NAME apollo)
endif()
install(FILES LICENSE THIRD_PARTY.md app/fonts/OFL.txt
  DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${APOLLO_INSTALL_NAME})

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Wpedantic -Werror -Wno-missing-field-initializers)
endif()

include(FetchContent)
FetchContent_Declare(Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.7.1)
FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
FetchContent_MakeAvailable(Catch2 nlohmann_json)
list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)

enable_testing()
add_subdirectory(core)
add_subdirectory(services)
include(Catch)
add_subdirectory(app)
add_subdirectory(aligner)
