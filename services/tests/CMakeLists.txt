# SPDX-License-Identifier: AGPL-3.0-or-later
include(Catch)

add_library(apollo_services_test_support STATIC
  support/test_main.cpp
  support/fake_http_server.cpp
  support/fake_http_server.hpp)
target_include_directories(apollo_services_test_support PUBLIC support)
target_link_libraries(apollo_services_test_support PUBLIC Qt6::Core Qt6::Network Catch2::Catch2)

# One test binary per area, apollo_<area>_tests, from every .cpp in tests/<area>/.
foreach(area exec net config taste subsonic lyrics art sync artists eq output player mpris runtime)
  file(GLOB tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${area}/*.cpp)
  if(tests)
    add_executable(apollo_${area}_tests ${tests})
    target_link_libraries(apollo_${area}_tests PRIVATE apollo_services_${area} apollo_services_test_support)
    target_compile_definitions(apollo_${area}_tests PRIVATE
      APOLLO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/${area}/data")
    catch_discover_tests(apollo_${area}_tests)
  endif()
endforeach()
