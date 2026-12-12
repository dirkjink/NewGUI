/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/version.hpp>

#include <string>

#include <gtest/gtest.h>

namespace {

TEST(VersionTest, LibraryMatchesHeaders) {
  // What is tested: The version compiled into the library against the
  // version in the headers the test is built with.
  // Success criteria: library_version_string() returns exactly version_string.
  // Why it matters: A program built against headers of another version than
  // the library it links would misbehave silently; this is how it can tell.
  EXPECT_STREQ(ngui::library_version_string(), ngui::version_string);
}

TEST(VersionTest, StringMatchesComponents) {
  // What is tested: The version string generated from the CMake project
  // version against the numeric components generated alongside it.
  // Success criteria: version_string equals "major.minor.patch" built from
  // version_major, version_minor and version_patch.
  // Why it matters: Both are generated from one template; a mismatch would
  // mean the template or its substitution is broken.
  //
  // Given
  const std::string expected = std::to_string(ngui::version_major) + "." +
                               std::to_string(ngui::version_minor) + "." +
                               std::to_string(ngui::version_patch);

  // When / Then
  EXPECT_EQ(expected, ngui::version_string);
}

}  // namespace
