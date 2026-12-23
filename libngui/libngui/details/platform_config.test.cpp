/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/details/platform_config.hpp>

#include <gtest/gtest.h>

// The flags expected, LIBNGUI_TEST_EXPECTED_OS and
// LIBNGUI_TEST_EXPECTED_COMPILER, and the compiler's major version come from
// libngui-platform-config-tests.cmake, from CMake's own view of the
// toolchain. The flags of other targets: platform_config_targets.cpp.

namespace {

// In #if, as code reads the flags, true and false count as 1 and 0.
#if LIBNGUI_IS(LIBNGUI_TEST_EXPECTED_OS)
constexpr bool expected_os_is_set = true;
#else
constexpr bool expected_os_is_set = false;
#endif

#if LIBNGUI_IS(LIBNGUI_TEST_EXPECTED_COMPILER)
constexpr bool expected_compiler_is_set = true;
#else
constexpr bool expected_compiler_is_set = false;
#endif

constexpr int count(bool first, bool second, bool third, bool fourth = false) {
  return (first ? 1 : 0) + (second ? 1 : 0) + (third ? 1 : 0) +
         (fourth ? 1 : 0);
}

}  // namespace

TEST(PlatformConfigTest, TheFlagsNameWhatCMakeFound) {
  // What is tested: The flags and the compiler's version in the platform
  // configuration header.
  // Success criteria: The flags of CMake's operating system and compiler are
  // true, exactly one flag of each group is, the standard library's included,
  // and the major version is the one of CMAKE_CXX_COMPILER_VERSION.
  // Why it matters: Clang defines __GNUC__ as well, and as clang-cl
  // _MSC_VER; a header that tested those first would report GCC or MSVC and
  // the code behind the flag would take the wrong branch without a message.
  //
  // Then
  EXPECT_TRUE(expected_os_is_set);
  EXPECT_TRUE(expected_compiler_is_set);
  EXPECT_EQ(count(LIBNGUI_IS(OS_LINUX), LIBNGUI_IS(OS_MACOS),
                  LIBNGUI_IS(OS_WINDOWS), LIBNGUI_IS(OS_FREEBSD)),
            1);
  EXPECT_EQ(count(ngui::details::compiler_clang, ngui::details::compiler_gcc,
                  ngui::details::compiler_msvc),
            1);
  EXPECT_EQ(count(LIBNGUI_IS(STDLIB_LIBCXX), LIBNGUI_IS(STDLIB_LIBSTDCXX),
                  LIBNGUI_IS(STDLIB_MSVC)),
            1);
  EXPECT_EQ(ngui::details::compiler_major_version,
            LIBNGUI_TEST_EXPECTED_COMPILER_MAJOR_VERSION);
}
