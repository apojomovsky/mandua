# Writes OUTPUT, a header describing this build. Runs at every build, but only
# touches the file when something changed, so nothing is rebuilt needlessly.
# Usage: cmake -DSOURCE=dir -DOUTPUT=file -DVERSION=x -DBUILD_TYPE=x
#        -DLIBRARIES=name=version,... -P build_info.cmake
set(COMMIT "unknown")
set(COMMIT_TIME 0)
find_program(GIT git)
if(NOT "$ENV{MANDUA_COMMIT}" STREQUAL "")
  # From outside of a container, which may not see the history.
  set(COMMIT "$ENV{MANDUA_COMMIT}")
  if("$ENV{MANDUA_COMMIT_TIME}" MATCHES "^[0-9]+$")
    set(COMMIT_TIME "$ENV{MANDUA_COMMIT_TIME}")
  endif()
elseif(GIT)
  execute_process(
    COMMAND ${GIT} -C ${SOURCE} show -s --format=%h%x20%cs
    OUTPUT_VARIABLE shown RESULT_VARIABLE failed ERROR_QUIET
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT failed)
    string(REGEX REPLACE "^([^ ]+) (.+)$" "\\1 (\\2)" COMMIT "${shown}")
    execute_process(
      COMMAND ${GIT} -C ${SOURCE} --no-optional-locks diff --quiet HEAD
      RESULT_VARIABLE changed ERROR_QUIET)
    execute_process(
      COMMAND ${GIT} -C ${SOURCE} show -s --format=%ct
      OUTPUT_VARIABLE COMMIT_TIME ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(changed)
      string(APPEND COMMIT ", modified")
    endif()
  endif()
endif()
if(NOT BUILD_TYPE)
  set(BUILD_TYPE "unspecified")
endif()
file(CONFIGURE OUTPUT ${OUTPUT} CONTENT [[
#pragma once
#define MANDUA_VERSION "@VERSION@"
#define MANDUA_COMMIT "@COMMIT@"
#define MANDUA_COMMIT_TIME "@COMMIT_TIME@"
#define MANDUA_BUILD_TYPE "@BUILD_TYPE@"
#define MANDUA_LIBRARIES "@LIBRARIES@"
]] @ONLY)
