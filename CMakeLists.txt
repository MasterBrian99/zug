cmake_minimum_required(VERSION 3.22)

project(
  zug
  VERSION 0.1.0
  DESCRIPTION "Classical chess-engine tooling family for Linux"
  LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are forbidden. Use a build/ directory.")
endif()

option(ZUG_BUILD_TESTS "Build the Zug test suite" ON)
option(ZUG_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
find_package(Threads REQUIRED)

add_subdirectory(third_party/unity)
add_subdirectory(src)
add_subdirectory(apps)

if(ZUG_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
