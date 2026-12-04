# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.27)

# Static libraries appear on a link line only as often as the linker needs
# them (CMake 3.29+): Apple's ld warns about repeated ones, which CMake adds
# for linkers that resolve in one pass.
if(POLICY CMP0156)
    cmake_policy(SET CMP0156 NEW)
endif()

project(NewGUI
    VERSION 0.1.0
    DESCRIPTION "Cross-platform C++ UI toolkit inspired by the Haiku Interface Kit"
    HOMEPAGE_URL "https://github.com/dirkjink/NewGUI"
    LANGUAGES CXX)

# Objective-C++ for the macOS tests of NSAccessibility (tests/sdl3/*.mm).
if(APPLE)
    enable_language(OBJCXX)
endif()

option(NGUI_BUILD_TESTS "Build the unit tests" ${PROJECT_IS_TOP_LEVEL})
# For applications that include NewGUI with add_subdirectory() and test their
# windows with it, without building NewGUI's own tests.
option(NGUI_BUILD_TESTKIT "Build the test kit (ngui::testkit, ngui::testkit_main)" ${NGUI_BUILD_TESTS})
option(NGUI_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(NGUI_COVERAGE "Instrument for coverage measurement (GCC and Clang)" OFF)
option(NGUI_BUILD_API_DOCS "Add the target ngui_api_docs (requires Doxygen)" OFF)
option(NGUI_FUZZING "Build the libFuzzer executables with sanitizers (Clang)" OFF)
option(NGUI_WITH_SKIA "Build with Skia (vcpkg feature skia)" OFF)
option(NGUI_WITH_BLEND2D "Build with Blend2D (vcpkg feature blend2d)" OFF)
option(NGUI_WITH_SDL3 "Build the SDL3 platform (vcpkg feature sdl3)" OFF)
option(NGUI_WITH_TEXT "Build the text subsystem (vcpkg feature text)" OFF)
option(NGUI_WITH_SVG "Build the vector icon renderer (vcpkg feature svg)" OFF)
# Off on macOS for now: Apple's ld -r leaves two of SDL's symbols global
# there (ADR-120, implementation status). Remove the exception once
# cmake/NguiHideSdl.cmake hides all of them.
if(APPLE)
    set(nguiHideSdlDefault OFF)
else()
    set(nguiHideSdlDefault ON)
endif()
option(NGUI_HIDE_SDL "Hide SDL from applications using ngui::sdl3 (static SDL, GCC, Clang)"
    ${nguiHideSdlDefault})
option(NGUI_WITH_ACCESSKIT "Screen readers through AccessKit (vcpkg feature accessibility)" OFF)
option(NGUI_BUILD_TOOLS "Build the tools ngui-hey and ngui-replay" ${PROJECT_IS_TOP_LEVEL})
option(NGUI_BUILD_EXAMPLES "Build the examples (needs Skia, SDL3, the text subsystem and SVG)" OFF)
option(NGUI_BUILD_BENCHMARKS "Build the benchmarks of the CPU path (needs Skia and the text subsystem)" OFF)

# Minimum compilers (CONVENTIONS.md, section 1). Clang 17 and 18 do get
# C++23, but not std::expected from libstdc++, so they fail later with less
# helpful errors.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
    message(FATAL_ERROR "NewGUI requires GCC 13 or newer")
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 19)
    message(FATAL_ERROR "NewGUI requires Clang 19 or newer")
endif()

if(NGUI_COVERAGE AND MSVC)
    message(FATAL_ERROR "NGUI_COVERAGE requires GCC or Clang")
endif()
if(NGUI_WITH_ACCESSKIT AND NOT NGUI_WITH_SDL3)
    message(FATAL_ERROR "NGUI_WITH_ACCESSKIT needs NGUI_WITH_SDL3")
endif()
if(NGUI_FUZZING AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "NGUI_FUZZING requires Clang (libFuzzer)")
endif()

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(NguiCompilerOptions)

add_subdirectory(src)

# before the tests, which run ngui-hey
if(NGUI_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(NGUI_BUILD_API_DOCS)
    include(NguiApiDocs)
endif()

if(NGUI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(NGUI_BUILD_BENCHMARKS)
    if(NOT NGUI_WITH_SKIA OR NOT NGUI_WITH_TEXT)
        message(FATAL_ERROR "NGUI_BUILD_BENCHMARKS needs NGUI_WITH_SKIA and NGUI_WITH_TEXT")
    endif()
    add_subdirectory(bench)
endif()

if(NGUI_BUILD_EXAMPLES)
    if(NOT NGUI_WITH_SKIA OR NOT NGUI_WITH_SDL3 OR NOT NGUI_WITH_TEXT OR NOT NGUI_WITH_SVG)
        message(FATAL_ERROR "NGUI_BUILD_EXAMPLES needs NGUI_WITH_SKIA, NGUI_WITH_SDL3, "
            "NGUI_WITH_TEXT and NGUI_WITH_SVG")
    endif()
    add_subdirectory(examples)
endif()
