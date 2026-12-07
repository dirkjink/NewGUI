# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Common compiler settings for all NewGUI targets (CONVENTIONS.md, section 1).
#
#   ngui_configure_target(<target>)
#   ngui_strip_in_release(<target>)
#
# Sets C++23 without compiler extensions (PUBLIC for libraries, PRIVATE for
# executables) and, with MSVC, the options NewGUI's sources need to compile
# at all. Warnings, warnings as errors, coverage, the sanitizers of the
# fuzz build and the prefix map of reproducible builds come from the presets
# (CMakePresets.json), as in the cmake-canonical template.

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
    endif()
endfunction()


# Strips one of NewGUI's programs (tools, examples, benchmarks) in Release
# builds: no symbol table and no debug information (ADR-121). The libraries
# stay as they are, so that an application can debug into NewGUI, and so do
# the other build types (RelWithDebInfo for CI and sanitizers, Debug for
# coverage).
#   - GCC and Clang on ELF: -s, the whole symbol table.
#   - Apple's linker: -S -x, debug information and local symbols; its -s is
#     obsolete, and strip afterwards would break the signature the linker
#     gives every arm64 program.
#   - MSVC: nothing; CMake's Release links without /DEBUG, so there is no
#     PDB, and an .exe carries no symbol table of its own.
function(ngui_strip_in_release target)
    if(MSVC)
        return()
    endif()
    if(APPLE)
        target_link_options(${target} PRIVATE "$<$<CONFIG:Release>:LINKER:-S,-x>")
    else()
        target_link_options(${target} PRIVATE "$<$<CONFIG:Release>:-s>")
    endif()
endfunction()
