# CMake build of `miette`, for projects that don't use cx: the library as the target miette::miette, its installation with
# a CMake package (find_package(miette)), and, when this is the top-level project, the tests, examples and benchmarks.
#
#   cmake -B build -DCMAKE_BUILD_TYPE=Release                 (-DBUILD_SHARED_LIBS=ON for a shared library)
#   cmake --build build && ctest --test-dir build
#   cmake --install build --prefix <dir>
#
# As a subproject (add_subdirectory or FetchContent), only the library target is defined. `result`, which the headers
# include, is the installed one, else the one of its release on GitHub.
#
# The version comes from cx.toml, which stays the only place it is written.

cmake_minimum_required(VERSION 3.23)

file(READ "${CMAKE_CURRENT_LIST_DIR}/cx.toml" _miette_manifest)
if(NOT _miette_manifest MATCHES "\nversion = \"([0-9]+\\.[0-9]+\\.[0-9]+)\"")
  message(FATAL_ERROR "miette: no version found in cx.toml")
endif()
set(_miette_version "${CMAKE_MATCH_1}")

project(miette
  VERSION "${_miette_version}"
  DESCRIPTION "Rust's miette for C++20: diagnostics with source snippets, labels, help and codes, rendered like a compiler"
  HOMEPAGE_URL "https://github.com/AKJ7/miette"
  LANGUAGES CXX)

include(CMakeDependentOption)
include(FetchContent)
include(GenerateExportHeader)
include(GNUInstallDirs)

option(BUILD_SHARED_LIBS "Build a shared library" OFF)
option(MIETTE_INSTALL "Generate the install target" ${PROJECT_IS_TOP_LEVEL})
cmake_dependent_option(MIETTE_BUILD_TESTS "Build the tests" ON "PROJECT_IS_TOP_LEVEL" OFF)
cmake_dependent_option(MIETTE_BUILD_EXAMPLES "Build the examples" OFF "PROJECT_IS_TOP_LEVEL" OFF)
cmake_dependent_option(MIETTE_BUILD_BENCHMARKS "Build the benchmarks" OFF "PROJECT_IS_TOP_LEVEL" OFF)
option(MIETTE_WARNINGS_AS_ERRORS "Treat warnings as errors in the library, tests, examples and benchmarks" OFF)

# --- result

set(_miette_result_version 1.6.0)
if(NOT TARGET result::result)
  find_package(result ${_miette_result_version} CONFIG QUIET)
  if(NOT result_FOUND)
    message(STATUS "miette: no installed `result`: fetching ${_miette_result_version}")
    # An installed miette needs an installed `result`.
    set(RESULT_INSTALL ${MIETTE_INSTALL})
    FetchContent_Declare(result
      GIT_REPOSITORY https://github.com/AKJ7/result
      GIT_TAG v${_miette_result_version}
      GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(result)
  endif()
endif()

# --- The library

set(_miette_headers
  include/miette/backtrace.hpp
  include/miette/debug.hpp
  include/miette/derive.hpp
  include/miette/detail/config.hpp
  include/miette/detail/parts.hpp
  include/miette/diagnostic.hpp
  include/miette/emitter.hpp
  include/miette/error.hpp
  include/miette/fix.hpp
  include/miette/format.hpp
  include/miette/graphical.hpp
  include/miette/handler.hpp
  include/miette/highlighter.hpp
  include/miette/interop.hpp
  include/miette/json.hpp
  include/miette/labeled_span.hpp
  include/miette/macros.hpp
  include/miette/miette.hpp
  include/miette/miette_diagnostic.hpp
  include/miette/narratable.hpp
  include/miette/report.hpp
  include/miette/report_handler.hpp
  include/miette/source_code.hpp
  include/miette/source_span.hpp
  include/miette/termination.hpp
  include/miette/testing.hpp
  include/miette/theme.hpp
  include/miette/word_wrap.hpp)
set(_miette_sources
  src/backtrace.cpp
  src/diagnostic.cpp
  src/emitter.cpp
  src/error.cpp
  src/fix.cpp
  src/highlight/languages.cpp
  src/highlight/syntax.cpp
  src/interop.cpp
  src/miette_diagnostic.cpp
  src/render/common.cpp
  src/render/debug.cpp
  src/render/format.cpp
  src/render/graphical.cpp
  src/render/handler.cpp
  src/render/json.cpp
  src/render/narratable.cpp
  src/render/sarif.cpp
  src/report.cpp
  src/source_code.cpp
  src/source_span.cpp
  src/term/posix.cpp
  src/term/terminal.cpp
  src/term/windows.cpp
  src/termination.cpp
  src/theme.cpp
  src/unicode/line_breaks.cpp
  src/unicode/tables.cpp
  src/unicode/text.cpp
  src/wrap/wrap.cpp)

if(PROJECT_IS_TOP_LEVEL)
  file(GLOB_RECURSE _miette_present RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS include/*.hpp src/*.cpp)
  list(REMOVE_ITEM _miette_present ${_miette_headers} ${_miette_sources})
  if(_miette_present)
    message(FATAL_ERROR "miette: CMakeLists.txt doesn't list ${_miette_present}")
  endif()
endif()

set(_miette_generated "${CMAKE_CURRENT_BINARY_DIR}/miette-include")

# The warnings of cx's `strict` lint level. The sources, tests and examples have characters in their strings.
function(_miette_set_warnings target)
  if(MSVC)
    target_compile_options("${target}" PRIVATE /W4 /permissive- /utf-8 $<$<BOOL:${MIETTE_WARNINGS_AS_ERRORS}>:/WX>)
  else()
    target_compile_options("${target}" PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wimplicit-fallthrough -Wnon-virtual-dtor -Woverloaded-virtual -Wshadow
      -Wsign-conversion $<$<BOOL:${MIETTE_WARNINGS_AS_ERRORS}>:-Werror>)
  endif()
endfunction()

function(_miette_add_library target)
  add_library("${target}" ${ARGN} ${_miette_sources})
  target_compile_features("${target}" PUBLIC cxx_std_20)
  target_link_libraries("${target}" PUBLIC result::result)
  target_include_directories("${target}" PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_sources("${target}"
    PUBLIC
      FILE_SET HEADERS
      BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/include" "${_miette_generated}"
      FILES ${_miette_headers} "${_miette_generated}/miette/export.hpp")
  set_target_properties("${target}" PROPERTIES
    CXX_EXTENSIONS OFF
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
  get_target_property(type "${target}" TYPE)
  if(NOT type STREQUAL "SHARED_LIBRARY")
    target_compile_definitions("${target}" PUBLIC MIETTE_STATIC_DEFINE)
  elseif(MSVC)
    # Members with types of the standard library: a program and the library must have the same one anyway.
    target_compile_options("${target}" PUBLIC /wd4251 /wd4275)
  endif()
  _miette_set_warnings("${target}")
endfunction()

_miette_add_library(miette)
add_library(miette::miette ALIAS miette)
generate_export_header(miette BASE_NAME MIETTE EXPORT_FILE_NAME "${_miette_generated}/miette/export.hpp")
# No binary compatibility before 1.0: a program needs the version it was built with.
set_target_properties(miette PROPERTIES VERSION "${PROJECT_VERSION}" SOVERSION "${PROJECT_VERSION}")

# --- Installation: headers, the library, the CMake package, the module interface unit and the debugger support

if(MIETTE_INSTALL)
  include(CMakePackageConfigHelpers)

  set(MIETTE_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/miette"
      CACHE STRING "Where to install the CMake package files, relative to the prefix")
  set(MIETTE_DATA_DIR "${CMAKE_INSTALL_DATADIR}/miette")

  install(TARGETS miette EXPORT miette-targets FILE_SET HEADERS)
  install(EXPORT miette-targets NAMESPACE miette:: DESTINATION "${MIETTE_CMAKE_DIR}")

  configure_package_config_file(cmake/miette-config.cmake.in "${PROJECT_BINARY_DIR}/miette-config.cmake"
    INSTALL_DESTINATION "${MIETTE_CMAKE_DIR}"
    PATH_VARS MIETTE_DATA_DIR)
  # Before 1.0, a minor release can change anything.
  write_basic_package_version_file("${PROJECT_BINARY_DIR}/miette-config-version.cmake" COMPATIBILITY SameMinorVersion)
  install(FILES "${PROJECT_BINARY_DIR}/miette-config.cmake" "${PROJECT_BINARY_DIR}/miette-config-version.cmake"
    DESTINATION "${MIETTE_CMAKE_DIR}")

  install(FILES modules/miette.cppm DESTINATION "${MIETTE_DATA_DIR}/modules")
  install(DIRECTORY tools/gdb tools/lldb tools/natvis DESTINATION "${MIETTE_DATA_DIR}")
  install(FILES LICENSE LICENSE-miette LICENSE-third-party DESTINATION "${CMAKE_INSTALL_DOCDIR}")
endif()

# --- Tests, examples and benchmarks

if(NOT (MIETTE_BUILD_TESTS OR MIETTE_BUILD_EXAMPLES OR MIETTE_BUILD_BENCHMARKS))
  return()
endif()

function(_miette_add_program target source library)
  add_executable("${target}" "${source}")
  target_link_libraries("${target}" PRIVATE "${library}")
  set_target_properties("${target}" PROPERTIES CXX_EXTENSIONS OFF)
  _miette_set_warnings("${target}")
endfunction()

if(MIETTE_BUILD_TESTS)
  enable_testing()
  find_package(GTest 1.14 CONFIG QUIET)
  if(NOT TARGET GTest::gmock)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK ON CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest
      GIT_REPOSITORY https://github.com/google/googletest
      GIT_TAG v1.17.0
      GIT_SHALLOW TRUE
      SYSTEM)
    FetchContent_MakeAvailable(googletest)
  endif()
  include(GoogleTest)

  # Some tests use what a shared library doesn't export.
  set(_miette_tested miette)
  if(BUILD_SHARED_LIBS)
    _miette_add_library(miette_for_tests STATIC EXCLUDE_FROM_ALL)
    set(_miette_tested miette_for_tests)
  endif()

  # Every file is its own test program, as with cx: there is one hook in a program.
  file(GLOB _miette_tests CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
  foreach(source IN LISTS _miette_tests)
    get_filename_component(name "${source}" NAME_WE)
    _miette_add_program("test_${name}" "${source}" "${_miette_tested}")
    target_include_directories("test_${name}" PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries("test_${name}" PRIVATE GTest::gtest_main GTest::gmock)
    gtest_discover_tests("test_${name}" TEST_PREFIX "${name}/" DISCOVERY_MODE PRE_TEST)
  endforeach()
endif()

if(MIETTE_BUILD_EXAMPLES)
  file(GLOB _miette_examples CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/examples/*.cpp")
  foreach(source IN LISTS _miette_examples)
    get_filename_component(name "${source}" NAME_WE)
    # The example `testing` is a test suite: it needs the GoogleTest of the tests.
    if(name STREQUAL "testing" AND NOT TARGET GTest::gmock)
      message(STATUS "miette: skipping the example `testing`, which needs MIETTE_BUILD_TESTS")
      continue()
    endif()
    _miette_add_program("example_${name}" "${source}" miette)
    if(name STREQUAL "testing")
      target_link_libraries("example_${name}" PRIVATE GTest::gmock)
    endif()
  endforeach()
endif()

if(MIETTE_BUILD_BENCHMARKS)
  find_package(benchmark 1.8 CONFIG QUIET)
  if(NOT benchmark_FOUND)
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(benchmark
      GIT_REPOSITORY https://github.com/google/benchmark
      GIT_TAG v1.10.0
      GIT_SHALLOW TRUE
      SYSTEM)
    FetchContent_MakeAvailable(benchmark)
  endif()

  file(GLOB _miette_benches CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/benches/*.cpp")
  foreach(source IN LISTS _miette_benches)
    get_filename_component(name "${source}" NAME_WE)
    _miette_add_program("bench_${name}" "${source}" miette)
    target_link_libraries("bench_${name}" PRIVATE benchmark::benchmark)
  endforeach()
endif()
