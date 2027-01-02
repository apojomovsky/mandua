find_package(ftxui CONFIG REQUIRED)
add_library(mandua_tui_lib colours.cc devices_panel.cc editor.cc folder.cc frames.cc panes.cc preview.cc setup_panel.cc table_panel.cc table_text.cc task_panel.cc trash_panel.cc tui.cc)
target_include_directories(mandua_tui_lib PUBLIC ..)
target_link_libraries(mandua_tui_lib PUBLIC mandua_shared mandua_diagram ftxui::component ftxui::dom ftxui::screen)
add_executable(mandua-tui main.cc)
target_link_libraries(mandua-tui PRIVATE mandua_tui_lib)

if(BUILD_TESTING)
  add_executable(mandua_terminal_tests
                 tests/frames_test.cc
                 tests/tui_colours_test.cc
                 tests/tui_diagrams_test.cc
                 tests/tui_editing_test.cc
                 tests/tui_folders_test.cc tests/tui_history_test.cc tests/tui_search_test.cc
                 tests/tui_menu_test.cc
                 tests/tui_mouse_test.cc
                 tests/tui_palette_test.cc
                 tests/tui_panes_test.cc
                 tests/tui_server_test.cc
                 tests/tui_setup_test.cc
                 tests/tui_spanish_test.cc
                 tests/tui_tables_test.cc
                 tests/tui_tabs_test.cc
                 tests/tui_tasks_test.cc
                 tests/tui_trash_test.cc
                 tests/tui_test.cc)
  target_link_libraries(mandua_terminal_tests PRIVATE mandua_tui_lib)
  mandua_discover_tests(mandua_terminal_tests)
endif()
