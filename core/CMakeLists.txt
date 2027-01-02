find_package(unofficial-sqlite3 CONFIG REQUIRED)
find_package(unofficial-sodium CONFIG REQUIRED)
find_package(httplib CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(md4c CONFIG REQUIRED)
if(NOT ANDROID)
  # Only computers show codes.
  find_package(unofficial-nayuki-qr-code-generator CONFIG REQUIRED)
endif()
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
# What reaches other networks, compiled into the development images; see docker/. It is loaded while running, and only by who needs it, so
# it goes beside what loads it.
set(MANDUA_REACH /opt/reach CACHE PATH "Folder of what reaches other networks")
find_path(REACH_INCLUDE mandua_reach.h PATHS ${MANDUA_REACH}/include NO_CMAKE_FIND_ROOT_PATH REQUIRED)
file(STRINGS "${REACH_INCLUDE}/../version" reach_version)
list(APPEND libraries "iroh=${reach_version}")
if(NOT ANDROID)
  file(GLOB reach_library "${MANDUA_REACH}/lib/*mandua_reach${CMAKE_SHARED_LIBRARY_SUFFIX}")
  file(COPY ${reach_library} DESTINATION "${CMAKE_BINARY_DIR}")
endif()
# Compiled there too.
set(MANDUA_ENGINE /opt/merman CACHE PATH "Folder of the diagram engine")
find_library(MERMAN merman_ffi PATHS ${MANDUA_ENGINE}/lib NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(MERMAN_INCLUDE merman.h PATHS ${MANDUA_ENGINE}/include NO_CMAKE_FIND_ROOT_PATH REQUIRED)
file(STRINGS "${MERMAN_INCLUDE}/../version" merman_version)
list(APPEND libraries "merman=${merman_version}")
list(SORT libraries)
list(JOIN libraries "," libraries)
set(build_info "${CMAKE_CURRENT_BINARY_DIR}/generated/mandua_build_info.h")
add_custom_target(mandua_build_info
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_SOURCE_DIR} -DOUTPUT=${build_info}
          -DVERSION=${PROJECT_VERSION} -DBUILD_TYPE=${CMAKE_BUILD_TYPE}
          -DLIBRARIES=${libraries} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/build_info.cmake
  BYPRODUCTS ${build_info} VERBATIM)
# The texts in other languages, as the table where they are looked up.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(spanish "${CMAKE_CURRENT_BINARY_DIR}/generated/spanish.h")
set(translations "${CMAKE_SOURCE_DIR}/scripts/translations.py")
add_custom_command(OUTPUT ${spanish}
  COMMAND ${Python3_EXECUTABLE} ${translations} ${CMAKE_CURRENT_SOURCE_DIR}/translations/es.po
          ${spanish} kSpanishTexts
  DEPENDS translations/es.po ${translations} VERBATIM)
add_custom_target(mandua_translations DEPENDS ${spanish})

add_library(mandua_core OBJECT src/about.cc src/attachments.cc src/code.cc src/copy.cc src/edit_session.cc src/files.cc src/format.cc src/items.cc src/language.cc src/live_view.cc src/markdown.cc src/markdown_store.cc src/table.cc src/table_form.cc src/dates.cc src/remind.cc src/reminders.cc src/repeat.cc src/tasks.cc src/date_picker.cc src/tasks_view.cc src/task_details.cc src/task_form.cc
            src/merge.cc src/note_history.cc src/note_names.cc src/note_order.cc src/note_search.cc src/note_tree.cc src/note_versions.cc src/excerpts.cc src/finder.cc src/fuzzy.cc src/recent_notes.cc src/pane_layout.cc src/scroll_motion.cc src/search_index.cc src/settings.cc src/sketch.cc src/notes_folder.cc src/places.cc src/text.cc src/theme.cc src/trash.cc src/trash_period.cc src/trash_view.cc src/vim.cc
            src/wiki_links.cc src/workspace.cc)
add_dependencies(mandua_core mandua_build_info mandua_translations)
target_include_directories(mandua_core PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_include_directories(mandua_core SYSTEM PRIVATE ${DTL_INCLUDE_DIRS})
target_compile_features(mandua_core PUBLIC cxx_std_20)
target_link_libraries(mandua_core PRIVATE unofficial::sqlite3::sqlite3 md4c::md4c)
if(NOT ANDROID)
  target_sources(mandua_core PRIVATE src/qr.cc)
  target_link_libraries(mandua_core PRIVATE unofficial::nayuki-qr-code-generator::nayuki-qr-code-generator)
endif()
if(MSVC)
  target_compile_options(mandua_core PRIVATE /W4 /WX)
else()
  target_compile_options(mandua_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_library(mandua_sync OBJECT src/sync/auto_sync.cc src/sync/changes.cc src/sync/connection.cc src/sync/connections.cc src/sync/data_directory.cc src/sync/devices.cc src/sync/device_list.cc src/sync/finder.cc src/sync/home_data.cc src/sync/home_server.cc src/sync/http.cc
            src/sync/identity.cc src/sync/joiner.cc src/sync/membership.cc src/sync/pairing.cc src/sync/phone_connection.cc src/sync/computer_connection.cc src/sync/away.cc src/sync/reach.cc src/sync/secret_files.cc src/sync/self.cc src/sync/server_setup.cc src/sync/server_store.cc src/sync/ssh.cc src/sync/ssh_linux.cc src/sync/ssh_windows.cc src/sync/setup.cc
            src/sync/state.cc src/sync/status.cc src/sync/sync.cc src/sync/vault.cc src/sync/versions.cc)
target_include_directories(mandua_sync PRIVATE src)
target_include_directories(mandua_sync SYSTEM PRIVATE "${REACH_INCLUDE}")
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
# An app of Android is a single library, so there it becomes part of it. The only
# program for Windows has nobody to share it with.
if(ANDROID OR WIN32)
  set(kind STATIC)
else()
  set(kind SHARED)
endif()
add_library(mandua_shared ${kind} $<TARGET_OBJECTS:mandua_core> $<TARGET_OBJECTS:mandua_sync>)
set_target_properties(mandua_shared PROPERTIES OUTPUT_NAME mandua)
target_include_directories(mandua_shared INTERFACE include)
target_compile_features(mandua_shared INTERFACE cxx_std_20)
target_link_libraries(mandua_shared PUBLIC Threads::Threads
                      PRIVATE unofficial-sodium::sodium unofficial::sqlite3::sqlite3 md4c::md4c
                              httplib::httplib OpenSSL::SSL OpenSSL::Crypto)
if(NOT ANDROID)
  target_link_libraries(mandua_shared PRIVATE unofficial::nayuki-qr-code-generator::nayuki-qr-code-generator)
endif()
if(UNIX AND NOT APPLE AND NOT ANDROID)
  target_link_options(mandua_shared PRIVATE
                      "LINKER:--exclude-libs,ALL,-Bsymbolic-functions,--no-undefined")
endif()

if(WIN32)
  # Gives ssh a password, which there takes no script.
  add_executable(mandua-answer src/sync/answer_windows.cc)
  target_link_options(mandua-answer PRIVATE -static)
endif()

# Apart, as only the apps draw: agents and the server do without the engine.
add_library(merman SHARED IMPORTED)
set_target_properties(merman PROPERTIES IMPORTED_LOCATION "${MERMAN}")
if(WIN32)
  # What was found describes the library, which is beside it.
  set_target_properties(merman PROPERTIES IMPORTED_IMPLIB "${MERMAN}"
                        IMPORTED_LOCATION "${MANDUA_ENGINE}/lib/merman_ffi.dll")
endif()
add_library(mandua_diagram ${kind} src/diagram.cc src/pdf.cc src/pdf_format.cc src/recovery_sheet.cc)
set_target_properties(mandua_diagram PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(mandua_diagram SYSTEM PRIVATE "${MERMAN_INCLUDE}")
target_link_libraries(mandua_diagram PUBLIC mandua_shared PRIVATE merman nlohmann_json::nlohmann_json)
if(UNIX AND NOT APPLE AND NOT ANDROID)
  target_link_options(mandua_diagram PRIVATE
                      "LINKER:--exclude-libs,ALL,-Bsymbolic-functions,--no-undefined")
endif()
if(NOT MSVC)
  target_compile_options(mandua_diagram PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(BUILD_TESTING)
  # Also gives the tests of the programs a home directory of their own.
  add_library(mandua_test_support OBJECT tests/own_home.cc)
  target_include_directories(mandua_test_support PUBLIC tests)
  target_link_libraries(mandua_test_support PUBLIC mandua_shared Catch2::Catch2WithMain)
  file(GLOB tests CONFIGURE_DEPENDS tests/*_test.cc)
  if(ANDROID)
    list(FILTER tests EXCLUDE REGEX "/qr_test\\.cc$")
  endif()
  add_executable(mandua_core_tests ${tests})
  target_include_directories(mandua_core_tests PRIVATE src)
  target_link_libraries(mandua_core_tests PRIVATE mandua_test_support mandua_diagram
                        nlohmann_json::nlohmann_json unofficial::sqlite3::sqlite3
                        unofficial-sodium::sodium OpenSSL::SSL OpenSSL::Crypto httplib::httplib)
  if(WIN32)
    # Says that paths and texts are UTF-8.
    enable_language(RC)
    target_sources(mandua_core_tests PRIVATE tests/windows.rc)
    add_executable(ssh-stand-in tests/ssh_stand_in.cc)
    target_link_options(ssh-stand-in PRIVATE -static)
  endif()
  mandua_discover_tests(mandua_core_tests TEST_SPEC "~[time]")
  # What they measure would depend on the tests beside them.
  if(NOT CMAKE_CROSSCOMPILING)
    catch_discover_tests(mandua_core_tests TEST_SPEC "[time]" PROPERTIES RUN_SERIAL ON LABELS time)
  endif()
endif()
