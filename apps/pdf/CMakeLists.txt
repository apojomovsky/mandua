# Apart from the others, which start sooner without what draws.
add_library(mandua_pdf_lib pdf_command.cc)
target_include_directories(mandua_pdf_lib PUBLIC ..)
target_link_libraries(mandua_pdf_lib PUBLIC mandua_shared mandua_diagram)
add_executable(mandua-pdf main.cc)
target_link_libraries(mandua-pdf PRIVATE mandua_pdf_lib)
# As they are installed, so that documents look the same.
if(EXISTS /opt/fonts)
  file(CREATE_LINK /opt/fonts "${CMAKE_BINARY_DIR}/fonts" SYMBOLIC)
endif()

if(BUILD_TESTING)
  add_executable(mandua_pdf_tests tests/pdf_command_test.cc)
  target_link_libraries(mandua_pdf_tests PRIVATE mandua_pdf_lib)
  mandua_discover_tests(mandua_pdf_tests)
  # Each part has other notes.
  foreach(first 0 100 200 300)
    add_test(NAME "generated notes from ${first} are read back whole"
             COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/tests/read_back.py" $<TARGET_FILE:mandua-pdf> 15 ${first})
  endforeach()
endif()
