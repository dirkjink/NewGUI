/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/private/foundation/environment.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace {

using namespace ngui::details;

TEST(EnvironmentTest, ChoicesIgnoreCaseAndUnknownValuesWarnOnce) {
  // What is tested: choice_value() of "Dark", "dark", "", an unset value and
  // "purple" (twice) for the choices light, dark and system; stderr
  // meanwhile.
  // Success criteria: "Dark" and "dark" are index 1; empty and unset are
  // no choice without a warning; "purple" is no choice, and stderr gets
  // one line naming the variable, the value and the choices, the second
  // time none.
  // Why it matters: Every variable of NewGUI reads its values the same
  // way: case does not matter, and a typo is told once instead of being
  // ignored silently (API consistency analysis 2026-12-16T15-02-14, finding
  // 76).
  //
  // Given
  static constexpr std::array<std::string_view, 3> choices = {"light", "dark",
                                                              "system"};
  const char* name = "NGUI_TEST_CHOICE";

  // When
  const std::optional<std::size_t> upper =
      choice_value(name, std::string("Dark"), choices);
  const std::optional<std::size_t> lower =
      choice_value(name, std::string("dark"), choices);
  testing::internal::CaptureStderr();
  const std::optional<std::size_t> empty =
      choice_value(name, std::string(), choices);
  const std::optional<std::size_t> unset =
      choice_value(name, std::nullopt, choices);
  const std::optional<std::size_t> unknown =
      choice_value(name, std::string("purple"), choices);
  const std::optional<std::size_t> again =
      choice_value(name, std::string("purple"), choices);
  const std::string warnings = testing::internal::GetCapturedStderr();

  // Then
  EXPECT_EQ(upper, 1U);
  EXPECT_EQ(lower, 1U);
  EXPECT_FALSE(empty.has_value());
  EXPECT_FALSE(unset.has_value());
  EXPECT_FALSE(unknown.has_value());
  EXPECT_FALSE(again.has_value());
  EXPECT_EQ(warnings,
            "ngui: NGUI_TEST_CHOICE = \"purple\": unknown, not light, dark or "
            "system; ignored\n");
}

TEST(EnvironmentTest, SwitchesTakeTheUsualWords) {
  // What is tested: switch_value() of 1, true, Yes, ON, 0, false, no, off,
  // the empty value, an unset value and "maybe".
  // Success criteria: The first four are on, all others off; only "maybe"
  // is warned about.
  // Why it matters: NGUI_UPDATE_SNAPSHOTS=true turned updating off and
  // NGUI_REMOTE_CONTROL=yes did nothing; a switch must mean what it says
  // (API consistency analysis 2026-12-16T15-02-14, finding 76).
  //
  // Given
  const char* name = "NGUI_TEST_SWITCH";
  std::string on;
  std::string off;

  // When
  testing::internal::CaptureStderr();
  for (const char* word :
       {"1", "true", "Yes", "ON", "0", "false", "no", "off", "", "maybe"}) {
    (switch_value(name, std::string(word)) ? on : off) += word;
    (switch_value(name, std::string(word)) ? on : off) += ",";
  }
  const bool unset = switch_value(name, std::nullopt);
  const std::string warnings = testing::internal::GetCapturedStderr();

  // Then
  EXPECT_EQ(on, "1,true,Yes,ON,");
  EXPECT_EQ(off, "0,false,no,off,,maybe,");
  EXPECT_FALSE(unset);
  EXPECT_NE(warnings.find("NGUI_TEST_SWITCH = \"maybe\": unknown"),
            std::string::npos);
  EXPECT_EQ(warnings.find('\n'), warnings.size() - 1);
}

TEST(EnvironmentTest, CaseIsIgnoredForAsciiLettersOnly) {
  // What is tested: equals_ignoring_case() of equal, differently cased,
  // differently long and differently spelled words.
  // Success criteria: Only words that differ at most in the case of ASCII
  // letters are equal.
  // Why it matters: The comparison of every enumerated value rests on it.
  //
  // When / Then
  EXPECT_TRUE(equals_ignoring_case("look:", "LOOK:"));
  EXPECT_TRUE(equals_ignoring_case("", ""));
  EXPECT_FALSE(equals_ignoring_case("look", "looks"));
  EXPECT_FALSE(equals_ignoring_case("dark", "dart"));
  EXPECT_FALSE(equals_ignoring_case("[", "{"));
}

}  // namespace
