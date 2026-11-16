add_library(apollo_core STATIC
  src/apollo/error.cpp)
target_include_directories(apollo_core PUBLIC src)
target_link_libraries(apollo_core PUBLIC nlohmann_json::nlohmann_json)

add_subdirectory(tests)
