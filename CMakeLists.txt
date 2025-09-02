cmake_minimum_required(VERSION 3.22)

project(
  zug
  VERSION 1.0.0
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
option(ZUG_ENABLE_SANITIZERS "Enable sanitizer instrumentation" OFF)
option(ZUG_ENABLE_COVERAGE "Enable coverage instrumentation" OFF)
set(ZUG_SANITIZER_TYPE
    "asan-ubsan"
    CACHE STRING "Sanitizer combination when ZUG_ENABLE_SANITIZERS is ON")
set_property(CACHE ZUG_SANITIZER_TYPE PROPERTY STRINGS asan-ubsan tsan)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(Sanitizers)
find_package(Threads REQUIRED)

add_subdirectory(third_party/unity)
add_subdirectory(src)
add_subdirectory(apps)

if(ZUG_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

install(FILES LICENSE README.md
        DESTINATION share/doc/zug)

set(CPACK_PACKAGE_NAME "zug")
set(CPACK_PACKAGE_VENDOR "Zug contributors")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Classical chess-engine tooling family")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_GENERATOR "TGZ")
set(CPACK_SOURCE_GENERATOR "TGZ")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
include(CPack)
