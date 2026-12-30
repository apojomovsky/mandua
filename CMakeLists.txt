cmake_minimum_required(VERSION 3.25)
project(mandua VERSION 0.1.1 LANGUAGES CXX)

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
  add_link_options(LINKER:--as-needed,--gc-sections,--icf=safe)
  if(ANDROID)
    add_link_options(LINKER:--pack-dyn-relocs=relr)
  else()
    add_link_options(LINKER:-z,pack-relative-relocs)
  endif()
endif()

if(WIN32)
  # One program, without libraries of the compiler beside it.
  add_link_options(-static)
  add_compile_definitions(_WIN32_WINNT=0x0A00 WINVER=0x0A00 NOMINMAX)
endif()

# All programs end up side by side, as once installed.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

if(BUILD_TESTING)
  find_package(Catch2 3 CONFIG REQUIRED)
  include(Catch)
  # Gives each test a home directory of its own.
  function(mandua_discover_tests target)
    target_link_libraries(${target} PRIVATE mandua_test_support)
    # Otherwise they run where CMake knows nothing about.
    if(NOT CMAKE_CROSSCOMPILING)
      catch_discover_tests(${target} ${ARGN})
    endif()
  endfunction()
endif()

# The library that every app shares, then the apps, none of which needs another.
add_subdirectory(core)
add_subdirectory(apps/android)
if(ANDROID)
  return()
endif()
option(MANDUA_GUI "Build the desktop application" ON)
if(UNIX AND NOT APPLE AND NOT CMAKE_CROSSCOMPILING)
  add_subdirectory(apps/remind)
endif()
if(MANDUA_GUI)
  add_subdirectory(apps/desktop)
endif()
# A trial for now: the other programs still need what only Linux has.
if(WIN32)
  return()
endif()
add_subdirectory(apps/terminal)
add_subdirectory(apps/cli)
add_subdirectory(apps/mcp)
add_subdirectory(apps/pdf)
add_subdirectory(apps/server)
