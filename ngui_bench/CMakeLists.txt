# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# The benchmarks of the CPU path (specification 24.12): what a frame costs
# by window size and scale, from recording to presenting; what a clip of
# many rectangles costs (14.2, 24.7). Google Benchmark (vcpkg feature
# bench); run ngui-bench with --benchmark_out=<file>.json. It needs the
# libraries ngui::skia, ngui::text and ngui::testkit; the workspace builds
# it with NEWGUI_BUILD_BENCHMARKS (preset bench).
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
        "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()
project(ngui_bench VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)

# In a workspace build the targets come from the sibling package; standalone
# they are found as an installed package. Same names in both cases.
if(NOT TARGET ngui::ngui)
    find_package(libngui 0.1 CONFIG REQUIRED)
endif()
foreach(library IN ITEMS skia text testkit)
    if(NOT TARGET ngui::${library})
        message(FATAL_ERROR "ngui_bench needs ngui::${library}: build libngui with "
            "LIBNGUI_WITH_SKIA, LIBNGUI_WITH_TEXT and LIBNGUI_BUILD_TESTKIT")
    endif()
endforeach()
find_package(benchmark CONFIG REQUIRED)

add_executable(ngui_bench
    ngui_bench/clip_bench.cpp
    ngui_bench/clip_bench.hpp
    ngui_bench/dispatch_bench.cpp
    ngui_bench/dispatch_bench.hpp
    ngui_bench/frame_bench.cpp)
set_target_properties(ngui_bench PROPERTIES OUTPUT_NAME ngui-bench)
# <ngui_bench/…> from the package root, as the template's include rule asks.
target_include_directories(ngui_bench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ngui_bench
    PRIVATE
        ngui::ngui
        ngui::skia
        ngui::testkit
        ngui::text
        benchmark::benchmark)
# Blend2D as a second backend to measure, where libngui has it.
if(TARGET ngui::blend2d)
    target_link_libraries(ngui_bench PRIVATE ngui::blend2d)
    target_compile_definitions(ngui_bench PRIVATE NGUI_BENCH_WITH_BLEND2D=1)
endif()
# Stripped in Release (ADR-121): GCC and Clang on ELF drop the symbol table,
# Apple's linker the debug information and local symbols (its -s is
# obsolete); MSVC writes no symbol table into an .exe. C++23 comes with
# ngui::ngui, the other compiler settings from the presets (ADR-097).
target_link_options(ngui_bench PRIVATE
    "$<$<AND:$<CONFIG:Release>,$<PLATFORM_ID:Darwin>>:LINKER:-S,-x>"
    "$<$<AND:$<CONFIG:Release>,$<NOT:$<OR:$<PLATFORM_ID:Darwin>,$<CXX_COMPILER_ID:MSVC>>>>:-s>")
# The program is not installed: a measuring tool for NewGUI's own development.
# Its license is, as that of every package (the template's rule LIC-4).
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/ngui_bench)
