# Compiled into the development image; see docker/dev.Dockerfile.
if(UNIX AND NOT APPLE AND NOT CMAKE_CROSSCOMPILING)
  set(wxWidgets_CONFIG_EXECUTABLE /opt/wx/bin/wx-config)
endif()
if(MINGW)
  # CMake does not find it when it is for another system; see docker/windows.Dockerfile.
  set(wx_config /opt/windows-wx/bin/wx-config)
  execute_process(COMMAND ${wx_config} --cxxflags OUTPUT_VARIABLE wxWidgets_CXX_FLAGS
                  OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND ${wx_config} --libs html,aui,stc,core,base
                  OUTPUT_VARIABLE wxWidgets_LIBRARIES
                  OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  string(REPLACE "-I" "-isystem" wxWidgets_CXX_FLAGS "${wxWidgets_CXX_FLAGS}")
  separate_arguments(wxWidgets_CXX_FLAGS)
  string(STRIP "${wxWidgets_LIBRARIES}" wxWidgets_LIBRARIES)
  separate_arguments(wxWidgets_LIBRARIES)
  set(CMAKE_RC_FLAGS "-I /opt/windows-wx/include/wx-3.2")
else()
  find_package(wxWidgets 3.2 REQUIRED COMPONENTS html aui stc core base)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/icon.svg ${CMAKE_SOURCE_DIR}/assets/logo-light.svg ${CMAKE_SOURCE_DIR}/assets/logo-dark.svg)
file(READ ${CMAKE_SOURCE_DIR}/assets/icon.svg ICON)
file(READ ${CMAKE_SOURCE_DIR}/assets/logo-light.svg LOGO_LIGHT)
file(READ ${CMAKE_SOURCE_DIR}/assets/logo-dark.svg LOGO_DARK)
configure_file(logo.h.in generated/mandua_logo.h @ONLY)
add_executable(mandua-gui about_dialog.cc attach.cc away_dialog.cc bar.cc commands.cc date_dialog.cc table_dialog.cc documents.cc editor.cc export.cc file_manager.cc find_bar.cc format_bar.cc frames.cc icons.cc insets.cc logo.cc main.cc
               main_frame.cc markdown_view.cc marks.cc names.cc page.cc note_list.cc notes_place.cc popup.cc question.cc palette.cc
               scroll.cc settings_dialog.cc sheet.cc strike.cc computer_dialog.cc device_dialog.cc phone_dialog.cc recovery_page.cc device_rows.cc devices_dialog.cc diagram_view.cc server_dialog.cc start_dialog.cc sync_dialog.cc sketch_panel.cc
               system_look.cc tab_art.cc tab_pane.cc table_view.cc theme.cc top_row.cc version_bar.cc
               reminders.cc staying.cc board.cc board_panel.cc task_card.cc masthead.cc
               empty_panel.cc welcome_panel.cc trash.cc trash_panel.cc)
target_include_directories(mandua-gui PRIVATE .. "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_include_directories(mandua-gui SYSTEM PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_compile_definitions(mandua-gui PRIVATE ${wxWidgets_DEFINITIONS})
target_compile_options(mandua-gui PRIVATE ${wxWidgets_CXX_FLAGS})
target_link_libraries(mandua-gui PRIVATE mandua_shared mandua_diagram ${wxWidgets_LIBRARIES})
if(WIN32)
  target_sources(mandua-gui PRIVATE windows.rc controls_windows.cc menus_windows.cc top_row_windows.cc tray_windows.cc login_windows.cc
                 ../remind/notifier_windows.cc)
  target_link_libraries(mandua-gui PRIVATE dwmapi comctl32 uxtheme runtimeobject)
  set_target_properties(mandua-gui PROPERTIES WIN32_EXECUTABLE ON)
  # With the icon, which is made from the same drawing as the others.
  set(icon ${CMAKE_CURRENT_BINARY_DIR}/generated/mandua.ico)
  add_custom_command(OUTPUT ${icon} DEPENDS ${CMAKE_SOURCE_DIR}/assets/icon.svg
                     COMMAND sh ${CMAKE_SOURCE_DIR}/scripts/windows_icon.sh
                             ${CMAKE_SOURCE_DIR}/assets/icon.svg ${icon} VERBATIM)
  set_source_files_properties(windows.rc PROPERTIES OBJECT_DEPENDS ${icon}
    INCLUDE_DIRECTORIES ${CMAKE_CURRENT_BINARY_DIR}/generated)
  string(REPLACE "." "," numbers "${PROJECT_VERSION}")
  file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/windows_version.h CONTENT
"#define MANDUA_VERSION_NUMBERS ${numbers},0
#define MANDUA_VERSION \"${PROJECT_VERSION}\"
")
endif()
if(UNIX AND NOT APPLE)
  # The old kind of path also serves the libraries that our libraries need.
  target_link_options(mandua-gui PRIVATE "LINKER:--disable-new-dtags")
endif()
if(UNIX AND NOT APPLE)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk+-3.0)
  pkg_check_modules(FONTCONFIG REQUIRED IMPORTED_TARGET fontconfig)
  target_sources(mandua-gui PRIVATE menus.cc tray.cc login.cc)
  target_link_libraries(mandua-gui PRIVATE PkgConfig::GTK PkgConfig::FONTCONFIG mandua_remind_lib)
  # What a screen reader finds, for the tests.
  add_library(mandua_names MODULE tests/names.cc)
  target_link_libraries(mandua_names PRIVATE PkgConfig::GTK)
  add_executable(mandua_phone tests/phone.cc)
  target_link_libraries(mandua_phone PRIVATE mandua_shared)
  # Shows all drawings, for a person to look at; see `make sketches`.
  add_executable(mandua_sketches EXCLUDE_FROM_ALL tests/sketches.cc menus.cc names.cc sketch_panel.cc theme.cc)
  target_include_directories(mandua_sketches PRIVATE ..)
  target_include_directories(mandua_sketches SYSTEM PRIVATE ${wxWidgets_INCLUDE_DIRS})
  target_compile_definitions(mandua_sketches PRIVATE ${wxWidgets_DEFINITIONS})
  target_compile_options(mandua_sketches PRIVATE ${wxWidgets_CXX_FLAGS})
  target_link_libraries(mandua_sketches PRIVATE mandua_shared ${wxWidgets_LIBRARIES} PkgConfig::GTK)
endif()
