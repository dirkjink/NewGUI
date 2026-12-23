/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Part of no library: the input of the tests libngui.details.platform_config.*
// (libngui-platform-config-tests.cmake), which compile it syntax only, for the
// target of the build and for others. It includes nothing but the header, so
// that no system header of the target is needed.
#include <libngui/details/platform_config.hpp>

#if !LIBNGUI_IS(LIBNGUI_TEST_EXPECTED_OS)
#  error "the flags do not name the expected operating system"
#endif
#if !LIBNGUI_IS(LIBNGUI_TEST_EXPECTED_COMPILER)
#  error "the flags do not name the expected compiler"
#endif
#if LIBNGUI_IS(OS_LINUX) + LIBNGUI_IS(OS_MACOS) + LIBNGUI_IS(OS_WINDOWS) + \
        LIBNGUI_IS(OS_FREEBSD) !=                                          \
    1
#  error "not exactly one operating system"
#endif
#if LIBNGUI_IS(COMPILER_CLANG) + LIBNGUI_IS(COMPILER_GCC) + \
        LIBNGUI_IS(COMPILER_MSVC) !=                        \
    1
#  error "not exactly one compiler"
#endif

static_assert(ngui::details::compiler_major_version > 0);
