/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// AccessKit's C header (cbindgen), with what it leaves to C: anonymous
// structs in unions, which C++ has as an extension only.

#include <libngui/details/platform_config.hpp>

#if LIBNGUI_IS(OS_WINDOWS)
// HWND for the Windows adapter
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
// names of NewGUI's own
#  undef CreateWindow
#endif

#if LIBNGUI_IS(COMPILER_MSVC)
#  pragma warning(push)
#  pragma warning(disable : 4201)
#else
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wpedantic"
#endif

#include <accesskit.h>

#if LIBNGUI_IS(COMPILER_MSVC)
#  pragma warning(pop)
#else
#  pragma GCC diagnostic pop
#endif
