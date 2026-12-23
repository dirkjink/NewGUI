/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
// Decimal numbers in text (decimal_text.hpp).

#include <libngui/private/foundation/decimal_text.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string>

namespace {

using ngui::details::decimal_from_text;
using ngui::details::read_decimal;

TEST(DecimalTextTest, NumbersAreReadAndEverythingElseIsRefused) {
  // What is tested: decimal_from_text() with whole numbers, numbers with a
  //   point at the start, inside and at the end, with a comma allowed and
  //   not, with 400 digits, and with a sign, an exponent, two points, a
  //   point alone, a space and nothing; read_decimal() in "x2.5.7px" from 1.
  // Success criteria: The numbers have their value, 400 digits are
  //   infinite; the rest is refused. read_decimal() gives 2.5 and stops at
  //   the second point.
  // Why it matters: SVG sizes, media queries, colors and the print panel
  //   read numbers with it, whatever the locale's decimal point is.
  //
  // Given
  const std::string text = "x2.5.7px";

  // When
  std::size_t at = 1;
  const std::optional<double> inside = read_decimal(text, at);
  std::size_t nowhere = 0;
  const std::optional<double> none = read_decimal(text, nowhere);

  // Then
  EXPECT_EQ(decimal_from_text("150"), 150.0);
  EXPECT_EQ(decimal_from_text(".5"), 0.5);
  EXPECT_EQ(decimal_from_text("87.5"), 87.5);
  EXPECT_EQ(decimal_from_text("3."), 3.0);
  EXPECT_EQ(decimal_from_text("87,5", ".,"), 87.5);
  EXPECT_GT(decimal_from_text(std::string(400, '9')).value_or(0), 1e308);
  for (const char* const refused :
       {"87,5", "-1", "+1", "1e3", "1.2.3", ".", " 1", ""}) {
    EXPECT_FALSE(decimal_from_text(refused).has_value()) << refused;
  }
  EXPECT_EQ(inside, 2.5);
  EXPECT_EQ(at, 4U);
  EXPECT_FALSE(none.has_value());
  EXPECT_EQ(nowhere, 0U);
}

}  // namespace
