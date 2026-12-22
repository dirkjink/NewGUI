/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/private/role_fonts.hpp>

#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>

#include <gtest/gtest.h>


using namespace ngui;

namespace {

void expect_fonts(const text::details::RoleFonts& fonts,
                  const look::LookFonts& named) {
  EXPECT_EQ(fonts.plain.family, named.plain.family);
  EXPECT_EQ(fonts.plain.style, named.plain.style);
  EXPECT_EQ(fonts.bold.family, named.bold.family);
  EXPECT_EQ(fonts.bold.style, named.bold.style);
  EXPECT_EQ(fonts.fixed.family, named.fixed.family);
  EXPECT_EQ(fonts.fixed.style, named.fixed.style);
}

}  // namespace

TEST(RoleFontsTest, TheyAreThoseOfTheCurrentLook) {
  // What is tested: role_fonts() before any look was chosen, with the look
  // "haiku" as the current one and with "be" again.
  // Success criteria: At first and at the end they are the fonts that the look
  // "be" names; with "haiku", which names none, the families are empty.
  // Why it matters: The text system does not know the looks (ADR-152). Its
  // first fonts are written down a second time there; if they differed from
  // those of the look "be", texts would change their font when a program
  // chooses the look it already has.
  //
  // Given
  const look::LookFonts be = look::create_be_look()->info().fonts;
  look::LookRegistry& registry = look::LookRegistry::get_default();

  // When
  const auto first = text::details::role_fonts();
  ASSERT_TRUE(registry.set_current("haiku").has_value());
  const auto haiku = text::details::role_fonts();
  ASSERT_TRUE(registry.set_current("be").has_value());
  const auto again = text::details::role_fonts();

  // Then
  expect_fonts(*first, be);
  EXPECT_TRUE(haiku->plain.family.empty());
  EXPECT_TRUE(haiku->bold.family.empty());
  EXPECT_TRUE(haiku->fixed.family.empty());
  expect_fonts(*again, be);
}
