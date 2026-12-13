/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Haiku's names (CONVENTION.md, section N3).
// NOLINTBEGIN(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)

#include <libngui/compat/private/support_defs.hpp>

#include <cstdint>
#include <type_traits>

#include <gtest/gtest.h>

namespace {

TEST(SupportDefsTest, AliasesMatchFixedWidthTypes) {
  // What is tested: The integer aliases of the compatibility layer (int8
  // ... uint64 in ngui::compat) against the fixed-width types of <cstdint>.
  // Success criteria: Every alias is the same type as its std:: counterpart
  // (checked at compile time), and two samples have the expected size.
  // Why it matters: The ported code keeps Haiku's names and calls the rest
  // of NewGUI, which uses the std:: types; that is only seamless if the
  // types are identical.
  static_assert(std::is_same_v<ngui::compat::int8, std::int8_t>);
  static_assert(std::is_same_v<ngui::compat::uint8, std::uint8_t>);
  static_assert(std::is_same_v<ngui::compat::int16, std::int16_t>);
  static_assert(std::is_same_v<ngui::compat::uint16, std::uint16_t>);
  static_assert(std::is_same_v<ngui::compat::int32, std::int32_t>);
  static_assert(std::is_same_v<ngui::compat::uint32, std::uint32_t>);
  static_assert(std::is_same_v<ngui::compat::int64, std::int64_t>);
  static_assert(std::is_same_v<ngui::compat::uint64, std::uint64_t>);

  EXPECT_EQ(sizeof(ngui::compat::int32), 4u);
  EXPECT_EQ(sizeof(ngui::compat::uint64), 8u);
}

}  // namespace

// NOLINTEND(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)
