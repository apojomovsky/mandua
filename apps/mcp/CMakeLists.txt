find_package(unofficial-sodium CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
add_library(mandua_mcp_lib export.cc freshness.cc server.cc)
target_include_directories(mandua_mcp_lib PUBLIC ..)
target_link_libraries(mandua_mcp_lib PUBLIC mandua_shared
                      PRIVATE unofficial-sodium::sodium nlohmann_json::nlohmann_json)
add_executable(mandua-mcp main.cc)
target_link_libraries(mandua-mcp PRIVATE mandua_mcp_lib)

if(BUILD_TESTING)
  add_executable(mandua_mcp_tests tests/mcp_test.cc)
  target_link_libraries(mandua_mcp_tests PRIVATE mandua_mcp_lib nlohmann_json::nlohmann_json)
  mandua_discover_tests(mandua_mcp_tests)
endif()
