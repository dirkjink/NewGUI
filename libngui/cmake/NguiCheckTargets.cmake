# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Compiles libngui/details/platform_config_targets.cpp for every target the
# platform configuration header knows, and for two it rejects, with Clang's
# --target, syntax only. The macros predefined for a target are then Clang's
# own, not a list written here. No header of a system or of a standard library
# is searched, so none of the target is needed.
# From the template cmake-canonical (libhello-check-targets.cmake).
#
#   cmake -DCOMPILER=<clang++> -DINCLUDE_DIR=<dir> -DSOURCE=<file>
#         -P NguiCheckTargets.cmake
#
# One line per target: <name>|<triple>|<options>|<expected>, where <expected>
# is "<os flag> <compiler flag>" or "error: <regular expression>". A line whose
# options remove __clang__ simulates another compiler on that target, from the
# macros Clang leaves: MSVC (_MSC_VER) and GCC (__GNUC__).
cmake_minimum_required(VERSION 3.28...4.4)

set(targets
    "linux|x86_64-linux-gnu||OS_LINUX COMPILER_CLANG"
    "macos|arm64-apple-macos13||OS_MACOS COMPILER_CLANG"
    "windows-clang-cl|x86_64-pc-windows-msvc||OS_WINDOWS COMPILER_CLANG"
    "windows-msvc (simulated)|x86_64-pc-windows-msvc|-U__clang__|OS_WINDOWS COMPILER_MSVC"
    "freebsd|x86_64-unknown-freebsd14||OS_FREEBSD COMPILER_CLANG"
    "freebsd-gcc (simulated)|x86_64-unknown-freebsd14|-U__clang__|OS_FREEBSD COMPILER_GCC"
    "android|aarch64-linux-android||error: unsupported operating system"
    "ios|arm64-apple-ios17||error: unsupported operating system")

set(failures "")
foreach(line IN LISTS targets)
    string(REPLACE "|" ";" fields "${line}")
    list(GET fields 0 name)
    list(GET fields 1 triple)
    list(GET fields 2 options)
    list(GET fields 3 expected)
    separate_arguments(options UNIX_COMMAND "${options}")
    if(expected MATCHES "^error: (.*)$")
        set(error "${CMAKE_MATCH_1}")
        set(flags "-DLIBNGUI_TEST_EXPECTED_OS=OS_LINUX" "-DLIBNGUI_TEST_EXPECTED_COMPILER=COMPILER_CLANG")
    else()
        set(error "")
        separate_arguments(flags UNIX_COMMAND "${expected}")
        list(GET flags 0 os)
        list(GET flags 1 compiler)
        set(flags "-DLIBNGUI_TEST_EXPECTED_OS=${os}" "-DLIBNGUI_TEST_EXPECTED_COMPILER=${compiler}")
    endif()
    execute_process(
        COMMAND "${COMPILER}" "--target=${triple}" -std=c++23 -fsyntax-only -nostdinc -nostdinc++
                "-I${INCLUDE_DIR}" ${flags} ${options} "${SOURCE}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE output)
    if(error STREQUAL "")
        if(result STREQUAL "0")
            message(STATUS "${name} (${triple}): ${expected}, as expected")
        else()
            list(APPEND failures "${name}")
            message("${name} (${triple}): expected ${expected}, but:\n${output}")
        endif()
    elseif(NOT result STREQUAL "0" AND output MATCHES "${error}")
        message(STATUS "${name} (${triple}): rejected, as expected")
    else()
        list(APPEND failures "${name}")
        message("${name} (${triple}): expected the error '${error}', but:\n${output}")
    endif()
endforeach()
if(failures)
    list(JOIN failures ", " failures)
    message(FATAL_ERROR "targets that the header does not report as expected: ${failures}")
endif()
