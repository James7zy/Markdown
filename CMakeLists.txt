cmake_minimum_required(VERSION 3.28)
project(markdow VERSION 0.1.13 LANGUAGES CXX)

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
  src/buffer/byte_source.cpp
  src/buffer/text_input.cpp
  src/buffer/flat_buffer.cpp
  src/buffer/piece_tree.cpp)
target_include_directories(markdow_core PUBLIC src)

# L3: bounded full-document Markdown parser (ADR-0013)
add_library(markdow_markdown STATIC src/markdown/parser.cpp src/markdown/reading.cpp src/markdown/inline.cpp src/markdown/resources.cpp src/markdown/raster.cpp)
target_link_libraries(markdow_markdown PUBLIC markdow_core)

# L3: OS-neutral editor core over a TextBuffer (ADR-0005 §5)
add_library(markdow_editor STATIC
  src/editor/document_tasks.cpp
  src/editor/document_open.cpp
  src/editor/document_save.cpp
  src/editor/literal_search.cpp
  src/editor/document_source.cpp
  src/editor/editor.cpp
  src/editor/graphemes.cpp
  src/editor/recovery.cpp
  src/editor/image_store.cpp
  src/editor/line_text.cpp
  src/editor/place.cpp
  src/editor/text_stats.cpp)
find_package(Threads REQUIRED)
target_link_libraries(markdow_editor PUBLIC markdow_core markdow_markdown Threads::Threads)

# L1: platform backend selected by target OS, never by #ifdef in core code
if(WIN32)
  add_library(markdow_platform STATIC src/platform/win32/platform_win32.cpp src/platform/win32/recovery_store.cpp)
  target_link_libraries(markdow_platform PUBLIC psapi advapi32 shell32 ole32 uuid)
else()
  add_library(markdow_platform STATIC src/platform/posix/platform_posix.cpp)
endif()
target_include_directories(markdow_platform PUBLIC src)
target_link_libraries(markdow_editor PUBLIC markdow_platform)

# L4: Win32 shell (ADR-0005). Windows only; all editing logic lives in markdow_editor.
if(WIN32)
  enable_language(RC)
  execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                  OUTPUT_VARIABLE MARKDOW_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT MARKDOW_COMMIT)
    set(MARKDOW_COMMIT unknown)
  endif()
  # MinGW windres does not report its includes to Ninja. Rebuild the resource on version changes.
  set_property(SOURCE src/app/win32/markdow.rc PROPERTY OBJECT_DEPENDS
    "${CMAKE_BINARY_DIR}/generated/app/win32/version.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/win32/resource.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/win32/markdow.ico"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/win32/markdow.manifest")
  add_library(markdow_images STATIC src/app/win32/local_image.cpp)
  target_link_libraries(markdow_images PUBLIC markdow_markdown markdow_platform PRIVATE ole32 uuid windowscodecs user32 gdi32)
  add_executable(markdow WIN32
    src/app/win32/main.cpp
    src/app/win32/crash_log.cpp
    src/app/win32/instances.cpp
    src/app/win32/places.cpp
    src/app/win32/main_window.cpp
    src/app/win32/text_view.cpp
    src/app/win32/markdow.rc)
  target_link_libraries(markdow PRIVATE markdow_editor markdow_platform markdow_images
    d2d1 dwrite dwmapi uxtheme imm32 comdlg32 ole32 shell32 user32 gdi32)
  configure_file(src/app/win32/version.h.in ${CMAKE_BINARY_DIR}/generated/app/win32/version.h)
  target_include_directories(markdow PRIVATE ${CMAKE_BINARY_DIR}/generated)
  target_compile_definitions(markdow PRIVATE UNICODE _UNICODE)
  target_link_options(markdow PRIVATE -municode)
  # Drives several of them at once, in the Wine and the VM gates (MKD-91).
  add_executable(markdow-starts tests/gui/starts.cpp tests/gui/restarts.cpp)
  target_include_directories(markdow-starts PRIVATE src ${CMAKE_BINARY_DIR}/generated)
  target_link_libraries(markdow-starts PRIVATE shell32 ole32 advapi32 user32)
  target_link_options(markdow-starts PRIVATE -municode)
  # Edits a file of 2 GiB with 512 MiB of memory; needs 11 GB of disk, so it is no part of the gates (MKD-50).
  add_executable(markdow-large tests/gui/large.cpp)
  target_link_libraries(markdow-large PRIVATE shell32 ole32 user32)
  target_link_options(markdow-large PRIVATE -municode)
  # Fills a small disk made for it, so it is no part of the gates (MKD-49).
  add_executable(markdow-full tests/gui/full.cpp)
  target_link_libraries(markdow-full PRIVATE shell32 ole32 user32)
  target_link_options(markdow-full PRIVATE -municode)
endif()

# Neutral harness library (everything in benchmarks/buffer except main.cpp)
add_library(markdow_harness STATIC
  benchmarks/buffer/docgen.cpp
  benchmarks/buffer/trace.cpp
  benchmarks/buffer/verify.cpp
  benchmarks/buffer/registry.cpp
  benchmarks/buffer/result_row.cpp)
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
  tests/unit/test_crash_stamp.cpp
  tests/unit/test_utf8.cpp
  tests/unit/test_flat_buffer.cpp
  tests/unit/test_docgen.cpp
  tests/unit/test_trace.cpp
  tests/unit/test_verify.cpp
  tests/unit/test_byte_source.cpp
  tests/unit/test_text_input.cpp
  tests/unit/test_file_source.cpp
  tests/unit/test_memory_gate.cpp
  tests/unit/test_result_row.cpp
  tests/unit/test_piece_tree.cpp
  tests/unit/test_redo.cpp
  tests/unit/test_editor.cpp
  tests/unit/test_markdown.cpp
  tests/unit/test_reading.cpp
  tests/unit/test_source_runs.cpp
  tests/unit/test_resources.cpp
  tests/unit/test_raster.cpp
  tests/unit/test_resource_files.cpp
  tests/unit/test_document_tasks.cpp
  tests/unit/test_document_open.cpp
  tests/unit/test_document_save.cpp
  tests/unit/test_literal_search.cpp
  tests/unit/test_replace.cpp
  tests/unit/test_recovery.cpp
  tests/unit/test_line_text.cpp
  tests/unit/test_place.cpp
  tests/unit/test_text_stats.cpp
  tests/unit/test_graphemes.cpp
  tests/unit/test_image_store.cpp
  tests/unit/test_save.cpp)
if(WIN32)
  target_link_libraries(markdow-unit PRIVATE markdow_images)
  target_sources(markdow-unit PRIVATE tests/unit/test_win32_path.cpp tests/unit/test_recovery_store.cpp)
endif()
target_include_directories(markdow-unit PRIVATE tests/unit)
target_link_libraries(markdow-unit PRIVATE markdow_harness markdow_editor markdow_markdown markdow_platform)

enable_testing()
add_test(NAME unit COMMAND markdow-unit)
add_executable(markdow-replace-allocation tests/unit/test_replace_allocation.cpp)
target_link_libraries(markdow-replace-allocation PRIVATE markdow_editor)
add_test(NAME replace_allocation COMMAND markdow-replace-allocation)
set_tests_properties(replace_allocation PROPERTIES TIMEOUT 30)
add_executable(markdow-source-runs-allocation tests/unit/test_source_runs_allocation.cpp)
target_link_libraries(markdow-source-runs-allocation PRIVATE markdow_markdown)
add_test(NAME source_runs_allocation COMMAND markdow-source-runs-allocation)
set_tests_properties(source_runs_allocation PROPERTIES TIMEOUT 30)
if(NOT WIN32)
  add_test(NAME unit_temp_isolation COMMAND bash "${CMAKE_SOURCE_DIR}/tests/unit/check_temp_isolation.sh" $<TARGET_FILE:markdow-unit>)
endif()

# CLI gate self-test (spec A3/A4): generated 64 KiB fixture
set(_fx ${CMAKE_BINARY_DIR}/fixture)
add_test(NAME gen_64k COMMAND markdow-bench gen --out ${_fx} --size 64k --seed 1)
set_tests_properties(gen_64k PROPERTIES FIXTURES_SETUP fx64k)
foreach(impl flat piecetree)
  foreach(kind typing random seek mixed)
    add_test(NAME cli_check_${impl}_${kind} COMMAND markdow-bench check --impl ${impl}
      --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-${kind}.trace)
    set_tests_properties(cli_check_${impl}_${kind} PROPERTIES FIXTURES_REQUIRED fx64k
      PASS_REGULAR_EXPRESSION "^PASS ${impl} ")
  endforeach()
endforeach()
# Fault self-tests must fail *verification*: exit code 1 and a "FAIL flat" line (spec F5, MKD-65).
# A usage error (exit 2) or a fault that never fired (spec F6) must not count as a caught fault.
set(_ee ${CMAKE_SOURCE_DIR}/tests/scripts/expect_exit.sh)
add_test(NAME cli_check_drop_edit COMMAND ${_ee} 1 "^FAIL flat " $<TARGET_FILE:markdow-bench> check --impl flat
  --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-random.trace --fault drop-edit:10)
add_test(NAME cli_check_line_off COMMAND ${_ee} 1 "^FAIL flat " $<TARGET_FILE:markdow-bench> check --impl flat
  --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-seek.trace --fault line-off:1)
# Spec MKD-59 P2: the planted fault is caught on the candidate too.
add_test(NAME cli_check_piecetree_drop_edit COMMAND ${_ee} 1 "^FAIL piecetree " $<TARGET_FILE:markdow-bench> check --impl piecetree
  --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-random.trace --fault drop-edit:10)
set_tests_properties(cli_check_piecetree_drop_edit PROPERTIES FIXTURES_REQUIRED fx64k PASS_REGULAR_EXPRESSION "^PASS")
add_test(NAME cli_check_unknown_fault COMMAND ${_ee} 2 "bad --fault" $<TARGET_FILE:markdow-bench> check --impl flat
  --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-random.trace --fault bogus:1)
add_test(NAME cli_check_fault_never_fired COMMAND ${_ee} 2 "never fired" $<TARGET_FILE:markdow-bench> check --impl flat
  --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-random.trace --fault drop-edit:1000000)
set_tests_properties(cli_check_drop_edit cli_check_line_off cli_check_unknown_fault cli_check_fault_never_fired
  PROPERTIES FIXTURES_REQUIRED fx64k PASS_REGULAR_EXPRESSION "^PASS")
# The wrapper itself must reject a matching line with exit 0, and a right exit code with the wrong line.
add_test(NAME expect_exit_rejects_zero_exit COMMAND ${_ee} 1 "^FAIL flat " sh -c "echo 'FAIL flat x'; exit 0")
add_test(NAME expect_exit_rejects_wrong_output COMMAND ${_ee} 1 "^FAIL flat " sh -c "echo nope; exit 1")
set_tests_properties(expect_exit_rejects_zero_exit expect_exit_rejects_wrong_output PROPERTIES
  PASS_REGULAR_EXPRESSION "^FAIL: ")

# ADR-0003 §2 doc-1g memory gate script (flat exempt).
set(_mg ${CMAKE_SOURCE_DIR}/scripts/check-memory-gate.sh)
add_test(NAME memory_gate_pass COMMAND ${_mg} ${CMAKE_SOURCE_DIR}/tests/scripts/fixtures/memory-gate-pass.tsv)
set_tests_properties(memory_gate_pass PROPERTIES PASS_REGULAR_EXPRESSION "^PASS")
add_test(NAME memory_gate_fail COMMAND ${_mg} ${CMAKE_SOURCE_DIR}/tests/scripts/fixtures/memory-gate-fail.tsv)
set_tests_properties(memory_gate_fail PROPERTIES PASS_REGULAR_EXPRESSION "^FAIL: ")
# Review (gate 2): no candidate rows, or a missing/zero peak, must not pass; old commits are ignored.
add_test(NAME memory_gate_no_rows COMMAND ${_mg} ${CMAKE_SOURCE_DIR}/tests/scripts/fixtures/memory-gate-header-only.tsv)
add_test(NAME memory_gate_zero_rss COMMAND ${_mg} ${CMAKE_SOURCE_DIR}/tests/scripts/fixtures/memory-gate-zero-rss.tsv)
set_tests_properties(memory_gate_no_rows memory_gate_zero_rss PROPERTIES PASS_REGULAR_EXPRESSION "^FAIL: ")
add_test(NAME memory_gate_this_commit_only COMMAND ${_mg} ${CMAKE_SOURCE_DIR}/tests/scripts/fixtures/memory-gate-history.tsv bbbbbbb)
set_tests_properties(memory_gate_this_commit_only PROPERTIES PASS_REGULAR_EXPRESSION "^PASS")

# ADR-0002 neutrality gate (spec A7, review F2): the real core must pass, every forbidden form must be caught.
set(_nc ${CMAKE_SOURCE_DIR}/scripts/check-neutrality.sh)
add_test(NAME neutrality_core COMMAND ${_nc} src/buffer src/editor src/markdown benchmarks/buffer WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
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

# Spec MKD-68 C6-C8: the code's header is the repo's header, every stored row is complete,
# and a real run emits a complete row the memory gate can read.
set(_rt ${CMAKE_SOURCE_DIR}/tests/scripts/check_results_tsv.sh)
add_test(NAME results_header_matches COMMAND ${_rt} header $<TARGET_FILE:markdow-bench> ${CMAKE_SOURCE_DIR}/research/results.tsv)
add_test(NAME results_rows_have_all_columns COMMAND ${_rt} columns $<TARGET_FILE:markdow-bench> ${CMAKE_SOURCE_DIR}/research/results.tsv)
add_test(NAME cli_run_row_complete COMMAND ${_rt} run $<TARGET_FILE:markdow-bench> ${_fx})
set_tests_properties(cli_run_row_complete PROPERTIES FIXTURES_REQUIRED fx64k)
set_tests_properties(results_header_matches results_rows_have_all_columns cli_run_row_complete
  PROPERTIES PASS_REGULAR_EXPRESSION "^PASS")
# Gate-2 review of MKD-68: the run check must fail when the memory gate cannot read the row (M1);
# benchmark.sh must refuse to append under a different header (m1); a failed stdout write is an error (m2).
add_test(NAME cli_run_row_rejects_unreadable_header COMMAND ${_rt} run ${CMAKE_SOURCE_DIR}/tests/scripts/fixtures/fake-bench-renamed-commit.sh ${_fx})
set_tests_properties(cli_run_row_rejects_unreadable_header PROPERTIES FIXTURES_REQUIRED fx64k
  ENVIRONMENT MARKDOW_REAL_BENCH=$<TARGET_FILE:markdow-bench> PASS_REGULAR_EXPRESSION "^FAIL: ")
set(_rh ${CMAKE_SOURCE_DIR}/scripts/check-results-header.sh)
add_test(NAME results_guard_rejects_old_header COMMAND ${_ee} 1 "^FAIL: " ${_rh} $<TARGET_FILE:markdow-bench>
  ${CMAKE_SOURCE_DIR}/tests/scripts/fixtures/results-25-columns.tsv)
add_test(NAME results_guard_creates_missing COMMAND sh -c
  "f=$(mktemp -u) && ${_rh} $<TARGET_FILE:markdow-bench> $f && [ \"$(cat $f)\" = \"$($<TARGET_FILE:markdow-bench> header)\" ] && echo PASS; rm -f $f")
add_test(NAME cli_run_write_failure COMMAND ${_ee} 2 "cannot write" sh -c
  "$<TARGET_FILE:markdow-bench> run --impl flat --doc ${_fx}/doc-64k-s1.md --trace ${_fx}/64k-s1-typing.trace --rep 1 --experiment ctest --commit 0000000 > /dev/full")
set_tests_properties(results_guard_rejects_old_header results_guard_creates_missing cli_run_write_failure
  PROPERTIES PASS_REGULAR_EXPRESSION "^PASS")
set_tests_properties(cli_run_write_failure PROPERTIES FIXTURES_REQUIRED fx64k)
