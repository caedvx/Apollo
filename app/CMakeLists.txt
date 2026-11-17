# SPDX-License-Identifier: AGPL-3.0-or-later
# Backdrop capture uses QuickPrivate (glass/backdrop.cpp): rebuild Apollo whenever Qt is updated.
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickPrivate ShaderTools Svg)
set(CMAKE_AUTOMOC ON)

file(GLOB_RECURSE ui_sources CONFIGURE_DEPENDS src/apollo/ui/*.cpp src/apollo/ui/*.hpp)
add_library(apollo_ui STATIC ${ui_sources})
target_include_directories(apollo_ui PUBLIC src)
target_link_libraries(apollo_ui PUBLIC apollo_services_runtime Qt6::Quick PRIVATE Qt6::QuickPrivate Qt6::Svg)

qt_add_shaders(apollo_ui "apollo_shaders"
  BATCHABLE
  PREFIX "/shaders"
  BASE shaders
  FILES shaders/rounded.vert shaders/rounded.frag shaders/glass.vert shaders/glass.frag
        shaders/cover.vert shaders/cover.frag shaders/cd_case.vert shaders/cd_case.frag)

file(GLOB font_files RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS fonts/*.ttf)
qt_add_resources(apollo_ui "apollo_fonts" PREFIX "/" FILES ${font_files})
file(GLOB icon_files RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS icons/*.svg)
qt_add_resources(apollo_ui "apollo_icons" PREFIX "/" FILES ${icon_files})

add_executable(apollo-spike tools/spike_main.cpp)
target_link_libraries(apollo-spike PRIVATE apollo_ui)

# One small window per component for visual checks: tools/demo_<name>.cpp becomes apollo-demo-<name>.
file(GLOB demo_files CONFIGURE_DEPENDS tools/demo_*.cpp)
foreach(demo ${demo_files})
  get_filename_component(name ${demo} NAME_WE)
  string(REPLACE "demo_" "apollo-demo-" target ${name})
  string(REPLACE "_" "-" target ${target})
  add_executable(${target} ${demo})
  target_link_libraries(${target} PRIVATE apollo_ui)
endforeach()

add_executable(apollo tools/apollo_main.cpp)
target_link_libraries(apollo PRIVATE apollo_ui)

set(apollo_packaging ${PROJECT_SOURCE_DIR}/packaging/arch)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/icons/apollo.svg)
  set(apollo_icon ${CMAKE_CURRENT_SOURCE_DIR}/icons/apollo.svg)
else()
  set(apollo_icon ${apollo_packaging}/apollo.svg)
endif()
install(PROGRAMS $<TARGET_FILE:apollo> DESTINATION ${CMAKE_INSTALL_BINDIR} RENAME ${APOLLO_INSTALL_NAME})
install(FILES ${apollo_packaging}/${APOLLO_INSTALL_NAME}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${apollo_icon} DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
  RENAME ${APOLLO_INSTALL_NAME}.svg)

# Logic tests for the UI layer (layout maths, springs, navigation); visual checks use scripts/gpu-capture.sh.
file(GLOB ui_tests CONFIGURE_DEPENDS tests/*.cpp)
add_executable(apollo_ui_tests ${ui_tests})
target_link_libraries(apollo_ui_tests PRIVATE apollo_ui Catch2::Catch2)
catch_discover_tests(apollo_ui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
