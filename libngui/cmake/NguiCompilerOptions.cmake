# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# The compiler settings of libngui's own targets (CONVENTION.md, section
# N5.2). Only libngui uses this file: a package shares no CMake code (LAY-5
# of the template); NewGUI's programs and libngui's tests get the same
# settings from the presets and C++23 from ngui::ngui (ADR-097).
#
#   ngui_configure_target(<target>)
#
# Sets C++23 without compiler extensions (PUBLIC for libraries, PRIVATE for
# executables), with MSVC the options NewGUI's sources need to compile at
# all, and with GCC and Clang the prefix maps of reproducible builds
# (ADR-098). Warnings, warnings as errors, coverage and the sanitizers of the
# fuzz build come from the presets (CMakePresets.json), as in the
# cmake-canonical template.

function(ngui_configure_target target)
    get_target_property(type ${target} TYPE)
    if(type STREQUAL "EXECUTABLE")
        set(standardScope PRIVATE)
    else()
        # The public headers use C++23, so consumers need it as well.
        set(standardScope PUBLIC)
    endif()

    target_compile_features(${target} ${standardScope} cxx_std_23)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)

    if(MSVC)
        # UTF-8 sources and string literals, __cplusplus as the standard
        # defines it, and the standard's rules instead of MSVC's extensions.
        target_compile_options(${target} PRIVATE /utf-8 /Zc:__cplusplus /permissive-)
    elseif(NOT CMAKE_CXX_FLAGS MATCHES "--coverage")
        # Reproducible builds (ADR-098): no absolute paths in the objects
        # (e.g. in __FILE__ or debug information). Unlike its other flags,
        # which the presets set, the package sets these itself, so that they
        # also hold when an application adds NewGUI with add_subdirectory()
        # and its own flags (CONVENTION.md, section N5.2, a deliberate deviation from
        # the template). Besides the sources, the debug information records
        # the build directory (the compilation directory, without a trailing
        # slash, and the generated sources) and vcpkg's headers. Below the
        # source directory, as with the presets, the first map covers them;
        # a build directory elsewhere needs the others. The compilation
        # directory is the root of the build tree, where Ninja runs, also
        # when libngui is a subdirectory of a workspace or an application.
        # Left out of a coverage build: the map also rewrites the paths in
        # the coverage notes, and gcovr could no longer find the sources.
        target_compile_options(${target} PRIVATE
            "-ffile-prefix-map=${PROJECT_SOURCE_DIR}/="
            "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build")  # LAY-6: build tree root
        if(VCPKG_INSTALLED_DIR)
            target_compile_options(${target} PRIVATE
                "-ffile-prefix-map=${VCPKG_INSTALLED_DIR}=vcpkg_installed")
        endif()
    endif()
endfunction()

