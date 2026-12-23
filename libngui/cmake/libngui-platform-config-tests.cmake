# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# The tests of libngui/details/platform_config.hpp, the one header that tests
# the macros of the compiler and the platform (ADR-155). The unit test compares
# the flags with what CMake found; the tests below it show that a mistake does
# not compile and, with Clang, that the header names every target it knows.
# They call the compiler with GCC's and Clang's options, so not with MSVC.
# Included by libngui-unit-tests.cmake.

if(NOT libngui_unit_tests)
    return()
endif()

set(libngui_expected_os UNSUPPORTED_OS)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(libngui_expected_os OS_LINUX)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(libngui_expected_os OS_MACOS)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(libngui_expected_os OS_WINDOWS)
elseif(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    set(libngui_expected_os OS_FREEBSD)
endif()
set(libngui_expected_compiler UNSUPPORTED_COMPILER)
if(CMAKE_CXX_COMPILER_ID MATCHES "^(Clang|AppleClang)$")
    set(libngui_expected_compiler COMPILER_CLANG)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(libngui_expected_compiler COMPILER_GCC)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(libngui_expected_compiler COMPILER_MSVC)
endif()
string(REGEX MATCH "^[0-9]+" libngui_expected_major "${CMAKE_CXX_COMPILER_VERSION}")

libngui_add_unit_test(libngui/details/platform_config.test.cpp)
target_compile_definitions(libngui.details.platform_config.test PRIVATE
    LIBNGUI_TEST_EXPECTED_OS=${libngui_expected_os}
    LIBNGUI_TEST_EXPECTED_COMPILER=${libngui_expected_compiler}
    LIBNGUI_TEST_EXPECTED_COMPILER_MAJOR_VERSION=${libngui_expected_major})

if(MSVC)
    return()
endif()

set(libngui_platform_source "${PROJECT_SOURCE_DIR}/libngui/details/platform_config_targets.cpp")
# libngui_expect_compile_error(<name> <source> <options> <diagnostic>)
function(libngui_expect_compile_error name source options expected)
    add_test(NAME libngui.details.platform_config.${name}
        COMMAND ${CMAKE_COMMAND}
            "-DCOMPILER=${CMAKE_CXX_COMPILER}" "-DINCLUDE_DIR=${PROJECT_SOURCE_DIR}"
            "-DOPTIONS=${options}" "-DSOURCE=${source}" "-DEXPECTED=${expected}"
            -P "${PROJECT_SOURCE_DIR}/cmake/NguiExpectCompileError.cmake")
endfunction()

# What is tested: a flag name that does not exist, read in #if.
# Success criteria: the source does not compile, with the preprocessor's
#   diagnostic (GCC: "missing binary operator", Clang names the flag).
# Why it matters: with #ifdef, a mistyped name is false and the code silently
#   takes the other branch.
libngui_expect_compile_error(unknown-flag "${libngui_platform_source}"
    "-DLIBNGUI_TEST_EXPECTED_OS=OS_LINUXX -DLIBNGUI_TEST_EXPECTED_COMPILER=${libngui_expected_compiler}"
    "missing binary operator|LIBNGUI_FLAG_OS_LINUXX")

# What is tested: a file that reads a flag without including the header.
# Success criteria: it does not compile, with the preprocessor's diagnostic.
# Why it matters: a forgotten include would otherwise make every flag false in
#   that file.
libngui_expect_compile_error(not-included
    "${PROJECT_SOURCE_DIR}/libngui/details/platform_config_not_included.cpp" ""
    "missing binary operator|LIBNGUI_IS")

# What is tested: the header on a target it does not know, simulated by
#   removing the macros it recognizes an operating system by.
# Success criteria: it stops with its message "unsupported operating system".
# Why it matters: an unknown target must stop the build, not leave every flag
#   of an operating system false.
libngui_expect_compile_error(unsupported-os "${libngui_platform_source}"
    "-nostdinc -nostdinc++ -U__linux__ -U__APPLE__ -U_WIN32 -U__FreeBSD__ -DLIBNGUI_TEST_EXPECTED_OS=${libngui_expected_os} -DLIBNGUI_TEST_EXPECTED_COMPILER=${libngui_expected_compiler}"
    "unsupported operating system")

if(CMAKE_CXX_COMPILER_ID MATCHES "^(Clang|AppleClang)$")
    # What is tested: the header compiled for Linux, macOS, Windows and
    #   FreeBSD, with MSVC and GCC simulated, and for Android and iOS.
    # Success criteria: each known target reports its operating system and its
    #   compiler; Android and iOS stop with "unsupported operating system".
    # Why it matters: a Linux build shows a mistake in the branches of the
    #   other platforms, before their CI jobs do.
    add_test(NAME libngui.details.platform_config.targets
        COMMAND ${CMAKE_COMMAND}
            "-DCOMPILER=${CMAKE_CXX_COMPILER}" "-DINCLUDE_DIR=${PROJECT_SOURCE_DIR}"
            "-DSOURCE=${libngui_platform_source}"
            -P "${PROJECT_SOURCE_DIR}/cmake/NguiCheckTargets.cmake")
endif()
