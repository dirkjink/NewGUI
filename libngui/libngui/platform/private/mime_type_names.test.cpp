/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/private/mime_type_names.hpp>

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace ngui::platform::details {
namespace {

TEST(MimeTypeNamesTest, ANameGivesItsMimeTypeWithoutParameters) {
  // What is tested: "text/plain" alone, with a charset, "UTF8_STRING",
  //   "text/plain-x", "image/png;q=1", "text/uri-list", "TEXT" and nothing.
  // Success criteria: "text/plain" for the first three, the type itself
  //   without its parameter for the next three, nothing for the last two.
  // Why it matters: XDND, the clipboard and OLE each compared these names; a
  //   type with a parameter was "image/png" from one and unknown to a view
  //   from another.
  //
  // Given
  const std::vector<std::string> names = {
      "text/plain",    "text/plain;charset=utf-8",
      "UTF8_STRING",   "text/plain-x",
      "image/png;q=1", "text/uri-list",
      "TEXT",          ""};

  // When
  std::vector<std::string> types;
  types.reserve(names.size());
  for (const std::string& name : names) {
    types.push_back(mime_of(name));
  }

  // Then
  EXPECT_EQ(types, (std::vector<std::string>{
                       "text/plain", "text/plain", "text/plain", "text/plain-x",
                       "image/png", "text/uri-list", "", ""}));
}

}  // namespace
}  // namespace ngui::platform::details
