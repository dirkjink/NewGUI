/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>

#include <expected>
#include <string>

#include <gtest/gtest.h>

namespace {

std::expected<int, ngui::Error> parse_positive(int value) {
  if (value <= 0) {
    return ngui::failure(ngui::ErrorCode::invalid_argument, "not positive");
  }
  return value;
}

TEST(ErrorTest, FailureBuildsTheUnexpectedValue) {
  // What is tested: A function returning std::expected<T, ngui::Error> that
  // reports an error with failure().
  // Success criteria: The success path carries the value; the error path
  // carries code and message.
  // Why it matters: This is the error model of the whole API (CONVENTION.md,
  // section N2.2); it replaces status_t and must stay this short to use.
  //
  // When
  const auto good = parse_positive(3);
  const auto bad = parse_positive(-3);

  // Then
  ASSERT_TRUE(good.has_value());
  EXPECT_EQ(*good, 3);
  ASSERT_FALSE(bad.has_value());
  EXPECT_EQ(bad.error(),
            (ngui::Error{ngui::ErrorCode::invalid_argument, "not positive"}));
}

TEST(ErrorTest, EveryCodeHasItsName) {
  // What is tested: error_code_name() for every code.
  // Success criteria: Each code maps to its name as written in the source.
  // Why it matters: Logs and test failures show the name; a missing case
  // would print "Unknown".
  //
  // When / Then
  using ngui::ErrorCode;
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::invalid_argument),
               "InvalidArgument");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::out_of_range), "OutOfRange");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::not_supported), "NotSupported");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::not_found), "NotFound");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::out_of_memory), "OutOfMemory");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::bad_data), "BadData");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::io_error), "IoError");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::timed_out), "TimedOut");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::bad_type), "BadType");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::bad_script_syntax),
               "BadScriptSyntax");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::already_exists),
               "AlreadyExists");
  EXPECT_STREQ(ngui::error_code_name(ErrorCode::conflict), "Conflict");
}

}  // namespace
