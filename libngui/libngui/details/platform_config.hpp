/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Internal: what the build is for. The operating system, the compiler
/// and the standard library, as flags for `#if` and as constants.

// The one file of libngui that tests the macros the compiler, the platform
// and the standard library predefine (_WIN32, __linux__, __clang__,
// __GLIBCXX__, ...). Everything else, the tests included, reads its flags
// through LIBNGUI_IS():
//
//   #if LIBNGUI_IS(OS_LINUX)
//
// A flag name that does not exist, or a file that uses LIBNGUI_IS() without
// including this header, does not compile. An #ifdef would compile and
// silently take the wrong branch. The layout check asks for it (ADR-155,
// rules PLAT-4 and PLAT-5 of the template cmake-canonical). Installed because
// <libngui/look/extension/look_plugin.hpp> and the functional tests, which
// also build against an installation, read the flags; no part of the API.

// The standard library names itself in its headers only. The check of the
// flags for other targets compiles without one (tests of
// libngui.details.platform_config); then no flag of a library is true.
#if __has_include(<version>)
#  include <version>
#endif

/// \cond
// Not in the API reference: internal, though installed.

// The flags must be macros: only the preprocessor can steer an #include or a
// declaration that does not compile on every target. The flag name is
// expanded before it is pasted: a name that is a macro itself gives a hard
// error, not a silent one.
// NOLINTBEGIN(cppcoreguidelines-macro-usage)
#define LIBNGUI_CAT_(a, b) a##b
#define LIBNGUI_CAT(a, b) LIBNGUI_CAT_(a, b)
#define LIBNGUI_IS(flag) (LIBNGUI_CAT(LIBNGUI_FLAG_, flag)())

// Operating system: exactly one flag is true.
// - Windows: _WIN32, for 32 and 64 bits.
// - macOS: __APPLE__ and __MACH__ also hold for iOS, tvOS and watchOS; the
//   deployment target macro is set for macOS only.
// - Linux: Android defines __linux__ as well and is no platform of NewGUI.
// - FreeBSD: recognized, since the socket and font code have a path for it;
//   no CI builds it.
#if defined(_WIN32)
#  define LIBNGUI_FLAG_OS_FREEBSD() false
#  define LIBNGUI_FLAG_OS_LINUX() false
#  define LIBNGUI_FLAG_OS_MACOS() false
#  define LIBNGUI_FLAG_OS_WINDOWS() true
#elif defined(__APPLE__) && defined(__MACH__) && \
    defined(__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__)
#  define LIBNGUI_FLAG_OS_FREEBSD() false
#  define LIBNGUI_FLAG_OS_LINUX() false
#  define LIBNGUI_FLAG_OS_MACOS() true
#  define LIBNGUI_FLAG_OS_WINDOWS() false
#elif defined(__linux__) && !defined(__ANDROID__)
#  define LIBNGUI_FLAG_OS_FREEBSD() false
#  define LIBNGUI_FLAG_OS_LINUX() true
#  define LIBNGUI_FLAG_OS_MACOS() false
#  define LIBNGUI_FLAG_OS_WINDOWS() false
#elif defined(__FreeBSD__)
#  define LIBNGUI_FLAG_OS_FREEBSD() true
#  define LIBNGUI_FLAG_OS_LINUX() false
#  define LIBNGUI_FLAG_OS_MACOS() false
#  define LIBNGUI_FLAG_OS_WINDOWS() false
#else
#  error \
      "libngui: unsupported operating system (Linux, macOS, Windows, FreeBSD)"
#endif

// Compiler: exactly one flag is true. Clang defines __GNUC__ as well, and as
// clang-cl _MSC_VER, so it is tested first.
#if defined(__clang__)
#  define LIBNGUI_FLAG_COMPILER_CLANG() true
#  define LIBNGUI_FLAG_COMPILER_GCC() false
#  define LIBNGUI_FLAG_COMPILER_MSVC() false
#elif defined(_MSC_VER)
#  define LIBNGUI_FLAG_COMPILER_CLANG() false
#  define LIBNGUI_FLAG_COMPILER_GCC() false
#  define LIBNGUI_FLAG_COMPILER_MSVC() true
#elif defined(__GNUC__)
#  define LIBNGUI_FLAG_COMPILER_CLANG() false
#  define LIBNGUI_FLAG_COMPILER_GCC() true
#  define LIBNGUI_FLAG_COMPILER_MSVC() false
#else
#  error "libngui: unsupported compiler (GCC, Clang, MSVC)"
#endif

// C++ standard library: one flag is true. STDLIB_MSVC also stands for the C
// runtime library of MSVC, which comes with it (clang-cl uses both).
#if defined(_LIBCPP_VERSION)
#  define LIBNGUI_FLAG_STDLIB_LIBCXX() true
#  define LIBNGUI_FLAG_STDLIB_LIBSTDCXX() false
#  define LIBNGUI_FLAG_STDLIB_MSVC() false
#elif defined(__GLIBCXX__)
#  define LIBNGUI_FLAG_STDLIB_LIBCXX() false
#  define LIBNGUI_FLAG_STDLIB_LIBSTDCXX() true
#  define LIBNGUI_FLAG_STDLIB_MSVC() false
#elif defined(_MSVC_STL_VERSION)
#  define LIBNGUI_FLAG_STDLIB_LIBCXX() false
#  define LIBNGUI_FLAG_STDLIB_LIBSTDCXX() false
#  define LIBNGUI_FLAG_STDLIB_MSVC() true
#elif __has_include(<version>)
#  error "libngui: unsupported C++ standard library (libstdc++, libc++, MSVC's)"
#else
#  define LIBNGUI_FLAG_STDLIB_LIBCXX() false
#  define LIBNGUI_FLAG_STDLIB_LIBSTDCXX() false
#  define LIBNGUI_FLAG_STDLIB_MSVC() false
#endif

// The C library is glibc, whose locales have more than POSIX asks for. False
// for musl on Linux.
#if defined(__GLIBC__)
#  define LIBNGUI_FLAG_LIBC_GLIBC() true
#else
#  define LIBNGUI_FLAG_LIBC_GLIBC() false
#endif
// NOLINTEND(cppcoreguidelines-macro-usage)
/// \endcond

namespace ngui::details {

// The flags as constants, for code that compiles on every target and only
// behaves differently: `if constexpr` instead of `#if`.
inline constexpr bool compiler_clang = LIBNGUI_IS(COMPILER_CLANG);
inline constexpr bool compiler_gcc = LIBNGUI_IS(COMPILER_GCC);
inline constexpr bool compiler_msvc = LIBNGUI_IS(COMPILER_MSVC);

// The compiler's major version: 14 for GCC 14.2, 19 for MSVC 19.40. Compare
// it only together with a compiler constant: each counts apart, and Apple's
// Clang counts versions of its own.
#if LIBNGUI_IS(COMPILER_CLANG)
inline constexpr int compiler_major_version = __clang_major__;
#elif LIBNGUI_IS(COMPILER_GCC)
inline constexpr int compiler_major_version = __GNUC__;
#else
inline constexpr int compiler_major_version = _MSC_VER / 100;
#endif

}  // namespace ngui::details
