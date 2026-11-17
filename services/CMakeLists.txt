# SPDX-License-Identifier: AGPL-3.0-or-later
set(CMAKE_AUTOMOC ON)

# One static library per area, apollo_services_<area>, built from every .cpp/.hpp in
# src/apollo/services/<area>/. Globbing means adding a file never needs an edit here.
function(apollo_services_area area)
  file(GLOB sources CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/apollo/services/${area}/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/apollo/services/${area}/*.hpp)
  add_library(apollo_services_${area} STATIC ${sources})
  set_target_properties(apollo_services_${area} PROPERTIES LINKER_LANGUAGE CXX)
  target_include_directories(apollo_services_${area} PUBLIC src)
  target_link_libraries(apollo_services_${area} PUBLIC apollo_core Qt6::Core ${ARGN})
endfunction()

apollo_services_area(exec)
apollo_services_area(net Qt6::Network apollo_services_exec)
apollo_services_area(api)
apollo_services_area(config)
target_compile_definitions(apollo_services_config PRIVATE APOLLO_DATA_DIR_NAME="${APOLLO_INSTALL_NAME}")
apollo_services_area(taste apollo_services_exec apollo_services_config)
apollo_services_area(subsonic apollo_services_net)
apollo_services_area(lyrics apollo_services_net apollo_services_config)
apollo_services_area(art Qt6::Gui apollo_services_net apollo_services_config)
apollo_services_area(sync apollo_services_net apollo_services_config)
apollo_services_area(artists apollo_services_net)
apollo_services_area(eq apollo_services_config)
apollo_services_area(output Qt6::DBus apollo_services_config)
apollo_services_area(player PkgConfig::MPV apollo_services_api apollo_services_eq apollo_services_output
  apollo_services_exec apollo_services_config)
apollo_services_area(mpris Qt6::DBus apollo_services_api)
apollo_services_area(runtime apollo_services_subsonic apollo_services_taste apollo_services_player
  apollo_services_eq apollo_services_output apollo_services_mpris apollo_services_art apollo_services_lyrics
  apollo_services_artists apollo_services_sync)

# Command-line entry for what exists before the UI: import the old app's data, check the login.
add_executable(apollo-services tools/apollo_services_main.cpp)
target_link_libraries(apollo-services PRIVATE apollo_services_runtime)
install(TARGETS apollo-services RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

add_subdirectory(tests)
