# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Workspace (superbuild): composes independent packages. Each package below
# also builds on its own; nothing here is required by them.
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
        "and CMakeFiles/, then use a preset: cmake --preset dev")
endif()
# The vcpkg features follow from the CMake options (API consistency analysis
# 2026-12-16T15-02-14, finding 75); the toolchain reads them at project().
include(libngui/cmake/NguiVcpkgFeatures.cmake)
ngui_vcpkg_features_from_options()

# The workspace version is the release version: the tag vX.Y.Z and
# "version-semver" in vcpkg.json must match it (.github/workflows/release.yml,
# docs/RELEASE.md). The packages keep their own versions in their project()
# calls. Both languages, because the presets set the flags of both; a package
# enables only the ones it uses.
project(NewGUI VERSION 0.1.0
    DESCRIPTION "Cross-platform C++ UI toolkit inspired by the Haiku Interface Kit"
    HOMEPAGE_URL "https://github.com/dirkjink/NewGUI"
    LANGUAGES C CXX)

include(CTest)

# Packages enable their tests by default only when top-level; in the
# workspace we want all of them.
set(LIBNGUI_BUILD_TESTS ON)
# The demo needs Skia, SDL3, SVG and the text subsystem of libngui, the
# gallery and the showcase SVG, text and Skia or Blend2D; the presets skia and
# skia-msvc build all three.
option(NEWGUI_BUILD_DEMO "Build the demo ngui-demo, the gallery ngui-gallery and the showcase ngui-showcase (need Skia, SDL3, SVG and text)" OFF)
# The gallery alone, for its screenshots without a screen: SVG, text and Skia
# or Blend2D; the preset docs builds it, the Docs workflow publishes them.
option(NEWGUI_BUILD_GALLERY "Build the gallery ngui-gallery (needs Skia or Blend2D, SVG and text)" OFF)
# The benchmarks need Skia and the text subsystem of libngui and drive their
# windows with its test kit, without GoogleTest; the preset bench builds them.
option(NEWGUI_BUILD_BENCHMARKS "Build the benchmarks ngui-bench (needs Skia and text)" OFF)
if(NEWGUI_BUILD_BENCHMARKS)
    set(LIBNGUI_BUILD_TESTKIT ON)
    set(LIBNGUI_BUILD_TESTKIT_MAIN OFF)
endif()

# Order matters only for if(NOT TARGET ...) lookups: producers first.
add_subdirectory(libngui)
add_subdirectory(ngui_hey)
add_subdirectory(ngui_replay)
if(NEWGUI_BUILD_DEMO)
    add_subdirectory(ngui_demo)
    add_subdirectory(ngui_showcase)
endif()
if(NEWGUI_BUILD_DEMO OR NEWGUI_BUILD_GALLERY)
    add_subdirectory(ngui_gallery)
endif()
if(NEWGUI_BUILD_BENCHMARKS)
    add_subdirectory(ngui_bench)
endif()

# The end-to-end tests of libngui run the built tools (remote control and
# recordings, specification 20.7 and 20.8); the tools are defined after the
# library, so the dependency is added here.
foreach(test IN ITEMS libngui.remote.details.hey.test libngui.remote.recording.test)
    if(TARGET ${test})
        add_dependencies(${test} ngui_hey ngui_replay)
    endif()
endforeach()
