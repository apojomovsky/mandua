cmake_minimum_required(VERSION 3.25)
project(mandua VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Programs find our library beside them here, and in lib/ once installed. The build
# folder is also used from other places than where it was built.
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
if(UNIX AND NOT APPLE)
  add_link_options($<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:LINKER:-rpath,$ORIGIN/lib>)
  # Smaller files: shorter relocations, and neither unused code, the same code twice nor
  # names that no other file needs.
  add_compile_options(-ffunction-sections -fdata-sections -fvisibility-inlines-hidden)
  add_link_options(LINKER:--as-needed,--gc-sections,--icf=safe,-z,pack-relative-relocs)
endif()

find_package(unofficial-sqlite3 CONFIG REQUIRED)
find_package(unofficial-sodium CONFIG REQUIRED)
find_package(httplib CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(ftxui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(md4c CONFIG REQUIRED)
find_path(DTL_INCLUDE_DIRS "dtl/dtl.hpp" REQUIRED)
# Versions as installed by vcpkg; test and build tools are left out.
file(GLOB packages RELATIVE "${VCPKG_INSTALLED_DIR}/vcpkg/info"
     "${VCPKG_INSTALLED_DIR}/vcpkg/info/*_${VCPKG_TARGET_TRIPLET}.list")
set(libraries)
foreach(package IN LISTS packages)
  if(NOT package MATCHES "^(catch2|vcpkg-)" AND package MATCHES "^([^_]+)_([^_#]+)")
    list(APPEND libraries "${CMAKE_MATCH_1}=${CMAKE_MATCH_2}")
  endif()
endforeach()
# Compiled into the development image; see the Dockerfile.
find_library(MERMAN merman_ffi PATHS /opt/merman/lib NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(MERMAN_INCLUDE merman.h PATHS /opt/merman/include NO_CMAKE_FIND_ROOT_PATH REQUIRED)
file(STRINGS "${MERMAN_INCLUDE}/../version" merman_version)
list(APPEND libraries "merman=${merman_version}")
list(SORT libraries)
list(JOIN libraries "," libraries)
set(build_info "${CMAKE_BINARY_DIR}/generated/mandua_build_info.h")
add_custom_target(mandua_build_info
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_SOURCE_DIR} -DOUTPUT=${build_info}
          -DVERSION=${PROJECT_VERSION} -DBUILD_TYPE=${CMAKE_BUILD_TYPE}
          -DLIBRARIES=${libraries} -P ${CMAKE_SOURCE_DIR}/cmake/build_info.cmake
  BYPRODUCTS ${build_info} VERBATIM)

add_library(mandua_core OBJECT src/about.cc src/attachments.cc src/edit_session.cc src/files.cc src/format.cc src/live_view.cc src/markdown.cc src/markdown_store.cc
            src/merge.cc src/note_tree.cc src/finder.cc src/fuzzy.cc src/recent_notes.cc src/pane_layout.cc src/scroll_motion.cc src/search_index.cc src/settings.cc src/notes_folder.cc src/text.cc src/theme.cc src/vim.cc
            src/wiki_links.cc src/workspace.cc)
add_dependencies(mandua_core mandua_build_info)
target_include_directories(mandua_core PUBLIC include PRIVATE "${CMAKE_BINARY_DIR}/generated")
target_include_directories(mandua_core SYSTEM PRIVATE ${DTL_INCLUDE_DIRS})
target_compile_features(mandua_core PUBLIC cxx_std_20)
target_link_libraries(mandua_core PRIVATE unofficial::sqlite3::sqlite3 md4c::md4c)
if(MSVC)
  target_compile_options(mandua_core PRIVATE /W4 /WX)
else()
  target_compile_options(mandua_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_library(mandua_sync OBJECT src/sync/auto_sync.cc src/sync/connection.cc src/sync/data_directory.cc src/sync/http.cc
            src/sync/identity.cc src/sync/server_store.cc src/sync/setup.cc
            src/sync/state.cc src/sync/status.cc src/sync/sync.cc src/sync/vault.cc)
target_include_directories(mandua_sync PRIVATE src)
find_package(Threads REQUIRED)
target_link_libraries(mandua_sync PUBLIC mandua_core Threads::Threads
                      PRIVATE unofficial-sodium::sodium unofficial::sqlite3::sqlite3
                              httplib::httplib nlohmann_json::nlohmann_json
                              OpenSSL::SSL OpenSSL::Crypto)
if(NOT MSVC)
  target_compile_options(mandua_sync PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

# What all programs use, once: most of it is encryption, networking and SQLite,
# which nothing else gets to see.
set_target_properties(mandua_core mandua_sync PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(mandua_shared SHARED $<TARGET_OBJECTS:mandua_core> $<TARGET_OBJECTS:mandua_sync>)
set_target_properties(mandua_shared PROPERTIES OUTPUT_NAME mandua)
target_include_directories(mandua_shared INTERFACE include)
target_compile_features(mandua_shared INTERFACE cxx_std_20)
target_link_libraries(mandua_shared PUBLIC Threads::Threads
                      PRIVATE unofficial-sodium::sodium unofficial::sqlite3::sqlite3 md4c::md4c
                              httplib::httplib OpenSSL::SSL OpenSSL::Crypto)
if(UNIX AND NOT APPLE)
  target_link_options(mandua_shared PRIVATE
                      "LINKER:--exclude-libs,ALL,-Bsymbolic-functions,--no-undefined")
endif()

# Apart, as only the apps draw: agents and the server do without the engine.
add_library(merman SHARED IMPORTED)
set_target_properties(merman PROPERTIES IMPORTED_LOCATION "${MERMAN}")
add_library(mandua_diagram src/diagram.cc)
target_include_directories(mandua_diagram SYSTEM PRIVATE "${MERMAN_INCLUDE}")
target_link_libraries(mandua_diagram PUBLIC mandua_shared PRIVATE merman nlohmann_json::nlohmann_json)
if(NOT MSVC)
  target_compile_options(mandua_diagram PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_executable(mandua-server src/server/main.cc)
target_link_libraries(mandua-server PRIVATE mandua_shared)

add_library(mandua_status src/status_command.cc)
target_include_directories(mandua_status PUBLIC src)
target_link_libraries(mandua_status PUBLIC mandua_shared PRIVATE nlohmann_json::nlohmann_json)
add_executable(mandua src/main.cc src/sync_command.cc)
target_include_directories(mandua PRIVATE src)
target_link_libraries(mandua PRIVATE mandua_status)

add_library(mandua_mcp_lib src/mcp/freshness.cc src/mcp/server.cc)
target_include_directories(mandua_mcp_lib PUBLIC src)
target_link_libraries(mandua_mcp_lib PUBLIC mandua_shared
                      PRIVATE unofficial-sodium::sodium nlohmann_json::nlohmann_json)
add_executable(mandua-mcp src/mcp/main.cc)
target_link_libraries(mandua-mcp PRIVATE mandua_mcp_lib)

add_library(mandua_tui_lib src/tui/colours.cc src/tui/editor.cc src/tui/folder.cc src/tui/panes.cc src/tui/preview.cc src/tui/setup_panel.cc src/tui/tui.cc)
target_include_directories(mandua_tui_lib PUBLIC src)
target_link_libraries(mandua_tui_lib PUBLIC mandua_shared mandua_diagram ftxui::component ftxui::dom ftxui::screen)
add_executable(mandua-tui src/tui/main.cc)
target_link_libraries(mandua-tui PRIVATE mandua_tui_lib)

option(MANDUA_GUI "Build the desktop application" ON)
if(MANDUA_GUI)
  # Compiled into the development image; see the Dockerfile.
  if(UNIX AND NOT APPLE AND NOT CMAKE_CROSSCOMPILING)
    set(wxWidgets_CONFIG_EXECUTABLE /opt/wx/bin/wx-config)
  endif()
  find_package(wxWidgets 3.2 REQUIRED COMPONENTS html aui stc core base)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS assets/icon.svg assets/logo-light.svg assets/logo-dark.svg)
  file(READ assets/icon.svg ICON)
  file(READ assets/logo-light.svg LOGO_LIGHT)
  file(READ assets/logo-dark.svg LOGO_DARK)
  configure_file(cmake/logo.h.in generated/mandua_logo.h @ONLY)
  add_executable(mandua-gui src/gui/about_dialog.cc src/gui/attach.cc src/gui/bar.cc src/gui/commands.cc src/gui/documents.cc src/gui/editor.cc src/gui/file_manager.cc src/gui/format_bar.cc src/gui/insets.cc src/gui/logo.cc src/gui/main.cc
                 src/gui/main_frame.cc src/gui/markdown_view.cc src/gui/marks.cc src/gui/page.cc src/gui/note_list.cc src/gui/palette.cc
                 src/gui/scroll.cc src/gui/settings_dialog.cc src/gui/strike.cc src/gui/device_dialog.cc src/gui/diagram_view.cc src/gui/sync_dialog.cc
                 src/gui/tab_art.cc src/gui/tab_pane.cc src/gui/theme.cc)
  target_include_directories(mandua-gui PRIVATE src "${CMAKE_BINARY_DIR}/generated")
  target_include_directories(mandua-gui SYSTEM PRIVATE ${wxWidgets_INCLUDE_DIRS})
  target_compile_definitions(mandua-gui PRIVATE ${wxWidgets_DEFINITIONS})
  target_compile_options(mandua-gui PRIVATE ${wxWidgets_CXX_FLAGS})
  target_link_libraries(mandua-gui PRIVATE mandua_shared mandua_diagram ${wxWidgets_LIBRARIES})
  if(UNIX AND NOT APPLE)
    # The old kind of path also serves the libraries that our libraries need.
    target_link_options(mandua-gui PRIVATE "LINKER:--disable-new-dtags")
  endif()
  if(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk+-3.0)
    pkg_check_modules(FONTCONFIG REQUIRED IMPORTED_TARGET fontconfig)
    target_link_libraries(mandua-gui PRIVATE PkgConfig::GTK PkgConfig::FONTCONFIG)
  endif()
endif()

if(BUILD_TESTING)
  find_package(Catch2 3 CONFIG REQUIRED)
  add_executable(mandua_core_tests tests/markdown_store_test.cc tests/search_index_test.cc
                 tests/workspace_test.cc tests/tui_test.cc tests/edit_session_test.cc
                 tests/note_tree_test.cc tests/finder_test.cc tests/mcp_test.cc tests/vim_test.cc
                 tests/settings_test.cc tests/merge_test.cc tests/sync_test.cc
                 tests/auto_sync_test.cc tests/markdown_test.cc tests/attachments_test.cc
                 tests/wiki_links_test.cc tests/pane_layout_test.cc tests/scroll_motion_test.cc
                 tests/connection_test.cc tests/setup_test.cc tests/live_sync_test.cc tests/tui_setup_test.cc tests/data_directory_test.cc tests/format_test.cc tests/live_view_test.cc tests/about_test.cc tests/status_test.cc tests/own_home.cc tests/diagram_test.cc)
  target_link_libraries(mandua_core_tests PRIVATE mandua_tui_lib mandua_mcp_lib mandua_status
                        nlohmann_json::nlohmann_json unofficial::sqlite3::sqlite3
                        Catch2::Catch2WithMain)
  include(Catch)
  catch_discover_tests(mandua_core_tests)
endif()
