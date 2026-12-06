cmake_minimum_required(VERSION 3.28)
project(markdow LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
add_compile_options(-Wall -Wextra)

# L2: OS/ISA-neutral core (ADR-0002)
add_library(markdow_core STATIC
  src/buffer/flat_buffer.cpp)
target_include_directories(markdow_core PUBLIC src)

# L1: platform backend selected by target OS, never by #ifdef in core code
if(WIN32)
  message(FATAL_ERROR "platform/win32 backend arrives in S-002")
else()
  add_library(markdow_platform STATIC src/platform/posix/platform_posix.cpp)
endif()
target_include_directories(markdow_platform PUBLIC src)

# Neutral harness library (everything in benchmarks/buffer except main.cpp)
add_library(markdow_harness STATIC
  benchmarks/buffer/docgen.cpp
  benchmarks/buffer/trace.cpp
  benchmarks/buffer/verify.cpp
  benchmarks/buffer/registry.cpp)
target_include_directories(markdow_harness PUBLIC benchmarks)
target_link_libraries(markdow_harness PUBLIC markdow_core)

string(TOUPPER "${CMAKE_BUILD_TYPE}" _bt)
string(STRIP "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${_bt}}" _flags)
add_executable(markdow-bench benchmarks/buffer/main.cpp)
target_link_libraries(markdow-bench PRIVATE markdow_harness markdow_platform)
target_compile_definitions(markdow-bench PRIVATE
  MARKDOW_BUILD_FLAGS="${_flags}")

add_executable(markdow-unit
  tests/unit/test_main.cpp
  tests/unit/test_utf8.cpp
  tests/unit/test_flat_buffer.cpp
  tests/unit/test_docgen.cpp
  tests/unit/test_trace.cpp
  tests/unit/test_verify.cpp)
target_include_directories(markdow-unit PRIVATE tests/unit)
target_link_libraries(markdow-unit PRIVATE markdow_harness)

enable_testing()
add_test(NAME unit COMMAND markdow-unit)

# CLI gate self-test (spec A3/A4): generated 64 KiB fixture
set(_fx ${CMAKE_BINARY_DIR}/fixture)
add_test(NAME gen_64k COMMAND markdow-bench gen --out ${_fx} --size 64k --seed 1)
set_tests_properties(gen_64k PROPERTIES FIXTURES_SETUP fx64k)
foreach(kind typing random seek mixed)
  add_test(NAME cli_check_flat_${kind} COMMAND markdow-bench check --impl flat
    --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-${kind}.trace)
  set_tests_properties(cli_check_flat_${kind} PROPERTIES FIXTURES_REQUIRED fx64k)
endforeach()
add_test(NAME cli_check_drop_edit COMMAND markdow-bench check --impl flat
  --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-random.trace --fault drop-edit:10)
add_test(NAME cli_check_line_off COMMAND markdow-bench check --impl flat
  --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-seek.trace --fault line-off:1)
# Must fail *verification* (exit 1, "FAIL ..."), not merely exit non-zero:
# WILL_FAIL would also accept a usage error (exit 2) and hide a broken gate.
set_tests_properties(cli_check_drop_edit cli_check_line_off PROPERTIES
  FIXTURES_REQUIRED fx64k PASS_REGULAR_EXPRESSION "^FAIL flat ")

# ADR-0002 neutrality gate (spec A7, review F2): the real core must pass, every forbidden form must be caught.
set(_nc ${CMAKE_SOURCE_DIR}/scripts/check-neutrality.sh)
add_test(NAME neutrality_core COMMAND ${_nc} src/buffer benchmarks/buffer WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME neutrality_allowed COMMAND ${_nc} tests/neutrality/allowed.hpp WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
file(GLOB _forbidden RELATIVE ${CMAKE_SOURCE_DIR} CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/neutrality/forbidden/*)
foreach(f ${_forbidden})
  get_filename_component(n ${f} NAME_WE)
  add_test(NAME neutrality_rejects_${n} COMMAND ${_nc} ${f} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  set_tests_properties(neutrality_rejects_${n} PROPERTIES PASS_REGULAR_EXPRESSION "^FAIL: ")
endforeach()

# Review F4: stale datasets are regenerated, current ones are reused.
add_test(NAME dataset_staleness COMMAND ${CMAKE_SOURCE_DIR}/tests/scripts/test_ensure_dataset.sh $<TARGET_FILE:markdow-bench>)
set_tests_properties(dataset_staleness PROPERTIES PASS_REGULAR_EXPRESSION "^PASS")
