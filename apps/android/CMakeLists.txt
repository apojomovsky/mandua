# The C++ part of the app. Gradle builds the rest and takes the library from here.
find_package(nlohmann_json CONFIG REQUIRED)
add_library(mandua_bridge OBJECT bridge/notebook.cc bridge/sketches.cc bridge/units.cc)
set_target_properties(mandua_bridge PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(mandua_bridge PUBLIC ..)
target_link_libraries(mandua_bridge PUBLIC mandua_shared PRIVATE mandua_diagram
  nlohmann_json::nlohmann_json)
target_compile_options(mandua_bridge PRIVATE -Wall -Wextra -Wpedantic -Werror)

# On a computer it is for the tests in Kotlin, which run in its Java machine.
if(ANDROID)
  set(JNI_INCLUDES "")
else()
  find_path(JNI_INCLUDES jni.h PATHS "$ENV{JAVA_HOME}/include")
endif()
if(ANDROID OR JNI_INCLUDES)
  add_library(mandua_android SHARED bridge/jni.cc)
  target_link_libraries(mandua_android PRIVATE mandua_bridge mandua_diagram)
  if(JNI_INCLUDES)
    target_include_directories(mandua_android SYSTEM PRIVATE "${JNI_INCLUDES}" "${JNI_INCLUDES}/linux")
  endif()
  target_link_options(mandua_android PRIVATE "LINKER:--exclude-libs,ALL,--no-undefined")
endif()

if(BUILD_TESTING AND NOT ANDROID)
  add_executable(mandua_android_tests tests/bridge_test.cc)
  target_link_libraries(mandua_android_tests PRIVATE mandua_bridge mandua_diagram
    nlohmann_json::nlohmann_json)
  mandua_discover_tests(mandua_android_tests)
  add_executable(mandua_computer tests/computer.cc)
  target_link_libraries(mandua_computer PRIVATE mandua_shared)
endif()
