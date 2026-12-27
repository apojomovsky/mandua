# Notifications of tasks on Linux, also while no app is open.
find_package(PkgConfig REQUIRED)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-unix-2.0)
add_library(mandua_remind_lib background.cc notifier.cc)
target_include_directories(mandua_remind_lib PUBLIC ..)
target_link_libraries(mandua_remind_lib PUBLIC mandua_shared PRIVATE PkgConfig::GIO)
add_executable(mandua-remind main.cc)
target_link_libraries(mandua-remind PRIVATE mandua_remind_lib PkgConfig::GIO)

if(BUILD_TESTING)
  # The notifications of a desktop, which tells what it is asked to show.
  add_executable(mandua-stand-in tests/stand_in.cc)
  target_link_libraries(mandua-stand-in PRIVATE PkgConfig::GIO)
  add_test(NAME "reminders with no app open"
           COMMAND dbus-run-session -- sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/remind_test.sh" ${CMAKE_BINARY_DIR})
endif()
