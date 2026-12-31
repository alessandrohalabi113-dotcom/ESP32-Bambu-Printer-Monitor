# Host build: the unit tests and the screen preview, both made from the firmware's own source files.
#
#   cmake -S test -B test/build/cmake
#   cmake --build test/build/cmake --parallel
#   ctest --test-dir test/build/cmake --output-on-failure
#   cmake --build test/build/cmake --target screens        # renders docs/screens/*.png
#
# ArduinoJson and LVGL are downloaded once. To use copies you already have, pass
#   -DFETCHCONTENT_SOURCE_DIR_ARDUINOJSON=<folder> -DFETCHCONTENT_SOURCE_DIR_LVGL=<folder>
cmake_minimum_required(VERSION 3.18)
project(printer_monitor_host C CXX)

if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(FW ${CMAKE_CURRENT_SOURCE_DIR}/../printer_monitor)

# SOURCE_SUBDIR names a folder that does not exist on purpose: only the files are wanted, not the projects' own build scripts.
include(FetchContent)
FetchContent_Declare(arduinojson
  URL https://github.com/bblanchon/ArduinoJson/archive/refs/tags/v7.4.3.tar.gz
  SOURCE_SUBDIR none)
FetchContent_MakeAvailable(arduinojson)

# The modules without Arduino code. test/run_tests.ps1 has the same list.
add_library(pm_core STATIC
  ${FW}/announce.cpp
  ${FW}/conn_classify.cpp
  ${FW}/gesture.cpp
  ${FW}/job_title.cpp
  ${FW}/msg_assembler.cpp
  ${FW}/notifications.cpp
  ${FW}/pm_config.cpp
  ${FW}/pm_format.cpp
  ${FW}/printer_state.cpp
  ${FW}/printer_view.cpp
  ${FW}/telemetry_parser.cpp)
target_include_directories(pm_core SYSTEM PUBLIC ${arduinojson_SOURCE_DIR}/src)
target_compile_definitions(pm_core PUBLIC PM_NO_USER_CONFIG)
if(NOT MSVC)
  target_compile_options(pm_core PUBLIC $<$<COMPILE_LANGUAGE:CXX>:-Wall$<SEMICOLON>-Wextra>)
endif()

# ---- unit tests ----
enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp)
add_executable(pm_tests ${TEST_SOURCES})
target_link_libraries(pm_tests PRIVATE pm_core)
target_compile_definitions(pm_tests PRIVATE FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME host_tests COMMAND pm_tests)

# ---- screen preview ----
find_package(ZLIB)
if(NOT ZLIB_FOUND)
  message(STATUS "zlib was not found: building the tests without the screen preview")
  return()
endif()

FetchContent_Declare(lvgl
  URL https://github.com/lvgl/lvgl/archive/refs/tags/v8.3.10.tar.gz
  SOURCE_SUBDIR none)
FetchContent_MakeAvailable(lvgl)
file(GLOB_RECURSE LVGL_SOURCES ${lvgl_SOURCE_DIR}/src/*.c)
add_library(lvgl8 STATIC ${LVGL_SOURCES})
target_include_directories(lvgl8 SYSTEM PUBLIC
  ${lvgl_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/../libraries_extra
  ${CMAKE_CURRENT_SOURCE_DIR}/preview)
target_compile_definitions(lvgl8 PUBLIC LV_CONF_INCLUDE_SIMPLE)
if(NOT MSVC)
  target_compile_options(lvgl8 PRIVATE -w)
endif()

add_executable(pm_preview preview/preview.cpp ${FW}/ui_pages.cpp)
target_link_libraries(pm_preview PRIVATE pm_core lvgl8 ZLIB::ZLIB)
add_test(NAME screens COMMAND pm_preview ${CMAKE_CURRENT_BINARY_DIR})
add_custom_target(screens
  COMMAND pm_preview ${CMAKE_CURRENT_SOURCE_DIR}/../docs/screens
  DEPENDS pm_preview
  VERBATIM)
