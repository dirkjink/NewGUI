# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# A fuzz target (*.fuzz.cpp next to the code, like a unit test) defines its
# body with LIBNGUI_FUZZ_TARGET (fuzz/fuzz_target.hpp) and checks the invariants
# of the code under test with LIBNGUI_FUZZ_CHECK (CONVENTION.md, section N6).
# fuzz/libfuzzer_main.cpp turns it into libFuzzer's entry point
# LLVMFuzzerTestOneInput. It is built one of two ways:
# - regression, in every test run and with any compiler: linked with
#   fuzz/regression_main.cpp, it replays the empty input and its corpus
#   fuzz/corpus/<target>/ (static configurations only, as unit tests);
# - with LIBNGUI_FUZZING (Clang, preset "fuzz"): a libFuzzer executable,
#   run by the nightly Fuzz workflow.
# The scaffold is the same for every target, so it is compiled once, as the
# object library libngui_fuzz_scaffold, and linked into each of them. An
# object library, not an archive: its objects hold main() and the entry
# point, which the linker must not leave out.
# Included by the package's CMakeLists.txt after libngui-unit-tests.cmake,
# whose settings the regression runs share.

if(LIBNGUI_FUZZING OR libngui_unit_tests)
    add_library(libngui_fuzz_scaffold OBJECT fuzz/libfuzzer_main.cpp)
    if(NOT LIBNGUI_FUZZING)
        target_sources(libngui_fuzz_scaffold PRIVATE fuzz/regression_main.cpp)
    endif()
    target_link_libraries(libngui_fuzz_scaffold PRIVATE ngui::ngui)
    target_include_directories(libngui_fuzz_scaffold PRIVATE "${PROJECT_SOURCE_DIR}/fuzz")
    ngui_configure_target(libngui_fuzz_scaffold)
endif()

# libngui/gfx/canvas.fuzz.cpp -> target libngui.gfx.canvas.fuzz
function(libngui_add_fuzz_target source)
    string(REGEX REPLACE "\\.cpp$" "" name "${source}")
    string(REPLACE "/" "." name "${name}")
    if(LIBNGUI_FUZZING)
        add_executable(${name} ${source})
        target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    elseif(libngui_unit_tests)
        add_executable(${name} ${source})
        add_test(NAME ${name} COMMAND ${name} "${PROJECT_SOURCE_DIR}/fuzz/corpus/${name}")
        set_tests_properties(${name} PROPERTIES
            TIMEOUT ${libngui_test_timeout}
            ENVIRONMENT "${libngui_sanitizer_environment}")
    else()
        return()
    endif()
    target_link_libraries(${name} PRIVATE libngui_fuzz_scaffold ngui::ngui ngui::testkit)
    # fuzz_target.hpp, and the shared helpers of the tests (gfx/region_invariants.hpp)
    target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/fuzz"
        "${PROJECT_SOURCE_DIR}/tests")
    foreach(library IN ITEMS text svg skia)
        if(TARGET ngui::${library})
            target_link_libraries(${name} PRIVATE ngui::${library})
        endif()
    endforeach()
    ngui_configure_target(${name})
endfunction()

# The targets are found by their file name (CONVENTION.md, section N6); the Fuzz
# workflow finds them the same way. Targets of optional
# libraries are left out when those are not built.
file(GLOB_RECURSE libngui_fuzz_sources RELATIVE "${PROJECT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/libngui/*.fuzz.cpp")
if(NOT LIBNGUI_WITH_TEXT)
    list(FILTER libngui_fuzz_sources EXCLUDE REGEX "/(text|text_layout|font_measure|font_load)\\.fuzz\\.cpp$")
endif()
if(NOT LIBNGUI_WITH_SVG)
    list(FILTER libngui_fuzz_sources EXCLUDE REGEX "/(vector_icon|media_queries|svg_cursor)\\.fuzz\\.cpp$")
endif()
if(NOT LIBNGUI_WITH_SKIA)
    list(FILTER libngui_fuzz_sources EXCLUDE REGEX "/(pdf_export|partial_frame)\\.fuzz\\.cpp$")
endif()
foreach(source IN LISTS libngui_fuzz_sources)
    libngui_add_fuzz_target(${source})
endforeach()
