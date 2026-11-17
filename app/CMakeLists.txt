# SPDX-License-Identifier: AGPL-3.0-or-later
# Backdrop capture uses QuickPrivate (glass/backdrop.cpp): rebuild Apollo whenever Qt is updated.
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickPrivate ShaderTools)
set(CMAKE_AUTOMOC ON)

file(GLOB_RECURSE ui_sources CONFIGURE_DEPENDS src/apollo/ui/*.cpp src/apollo/ui/*.hpp)
add_library(apollo_ui STATIC ${ui_sources})
target_include_directories(apollo_ui PUBLIC src)
target_link_libraries(apollo_ui PUBLIC apollo_services_runtime Qt6::Quick PRIVATE Qt6::QuickPrivate)

qt_add_shaders(apollo_ui "apollo_shaders"
  BATCHABLE
  PREFIX "/shaders"
  BASE shaders
  FILES shaders/rounded.vert shaders/rounded.frag shaders/glass.vert shaders/glass.frag)

file(GLOB font_files RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS fonts/*.ttf)
qt_add_resources(apollo_ui "apollo_fonts" PREFIX "/" FILES ${font_files})

add_executable(apollo-spike tools/spike_main.cpp)
target_link_libraries(apollo-spike PRIVATE apollo_ui)
