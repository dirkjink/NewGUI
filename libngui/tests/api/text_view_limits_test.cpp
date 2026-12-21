/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The limits and filters of a TextView: what does not fit, text typed by
// assistive technology or an input method under the limits, and
// disallowed characters and ranges of code points.

#include "api/text_view_window.hpp"
#include "look/stub_look.hpp"
#include "support/bytes.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using namespace ngui::test;

TEST(TextViewLimitsTest, WhatDoesNotFitChangesNothing) {
  // What is tested: Text views at their set_max_bytes() limit: "abcd" (at
  // most 5) with "bc" selected, where a character of four bytes is typed,
  // then its text runs for assistive technology are read; "abcdefghij"
  // (at most 10) with the caret at 0, where "x" is typed and undone;
  // the same text with "ab" selected, where "XYZ" is pasted and undone.
  // Success criteria: Nothing changes: the texts stay as they were, the
  // selections too, there is nothing to undo after the typing, and an
  // undo leaves the text alone. The text runs read "abcd".
  // Why it matters: Text that does not fit used to delete the selection
  // it replaced without being inserted, leaving the layout behind the
  // text (reading it for a screen reader threw); its undo record
  // deleted text that was never inserted.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Clipboard clipboard("limits");
  widgets::TextView source({0, 0, 200, 50}, "source", {0, 0, 200, 50});
  source.set_text("XYZ");
  source.select_all();
  source.copy(&clipboard);
  widgets::TextView over({0, 0, 200, 50}, "over", {0, 0, 200, 50});
  over.set_text("abcd");
  over.set_max_bytes(5);
  over.select(1, 3);
  widgets::TextView typed({0, 0, 200, 50}, "typed", {0, 0, 200, 50});
  typed.set_text("abcdefghij");
  typed.set_max_bytes(10);
  widgets::TextView pasted({0, 0, 200, 50}, "pasted", {0, 0, 200, 50});
  pasted.set_text("abcdefghij");
  pasted.set_max_bytes(10);
  pasted.select(0, 2);

  // When
  over.key_down("\xf0\x9f\x98\x80");
  std::vector<accessibility::AccessibleItem> runs;
  over.get_accessible_text(&runs, nullptr);
  std::int32_t over_start = -1;
  std::int32_t over_end = -1;
  over.get_selection(&over_start, &over_end);
  typed.key_down("x");
  const widgets::UndoState typed_undo = typed.undo_state(nullptr);
  typed.undo(&clipboard);
  pasted.paste(&clipboard);
  const std::string after_paste(pasted.text());
  std::int32_t pasted_start = -1;
  std::int32_t pasted_end = -1;
  pasted.get_selection(&pasted_start, &pasted_end);
  pasted.undo(&clipboard);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(over.text(), "abcd");
  EXPECT_EQ(over_start, 1);
  EXPECT_EQ(over_end, 3);
  ASSERT_EQ(runs.size(), 1U);
  EXPECT_EQ(runs[0].info.value, "abcd");
  EXPECT_EQ(typed_undo, widgets::UndoState::unavailable);
  EXPECT_EQ(typed.text(), "abcdefghij");
  EXPECT_EQ(after_paste, "abcdefghij");
  EXPECT_EQ(pasted_start, 0);
  EXPECT_EQ(pasted_end, 2);
  EXPECT_EQ(pasted.text(), "abcdefghij");
}

TEST(TextViewLimitsTest, AssistiveTechnologyTypesUnderTheLimits) {
  // What is tested: Text that assistive technology sets
  // (perform_accessible_action()): set_value "abcdefgh" in a view with "12"
  // and set_max_bytes(5), then undone; SetValue "abcd\xC3\xA9" ("\xC3\xA9"
  // two bytes, the fifth and sixth) at most 5; replace_selected_text "axb"
  // with disallow_char('x') in an empty view; replace_selected_text "12345"
  // for "el" selected in "hello" at most 7, then undone.
  // Success criteria: "abcde" with the caret at 5, and the undo brings
  // "12" back; "abcd" (the cut before the two-byte character, not inside
  // it); "ab"; "h1234lo" (the room the rest of the text leaves, 4 bytes)
  // with the caret at 5, and the undo brings "hello" back.
  // Why it matters: Text set by assistive technology counts as typing
  // (ADR-006); it bypassed max_bytes() and disallow_char(), so
  // text_length() could exceed max_bytes().
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const auto value_of = [](std::string_view text) {
    Message data;
    (void)data.add_string("value", text);
    return data;
  };
  widgets::TextView set({0, 0, 200, 50}, "set", {0, 0, 200, 50});
  set.set_text("12");
  set.set_max_bytes(5);
  widgets::TextView wide({0, 0, 200, 50}, "wide", {0, 0, 200, 50});
  wide.set_max_bytes(5);
  widgets::TextView filtered({0, 0, 200, 50}, "filtered", {0, 0, 200, 50});
  filtered.disallow_char('x');
  widgets::TextView replaced({0, 0, 200, 50}, "replaced", {0, 0, 200, 50});
  replaced.set_text("hello");
  replaced.set_max_bytes(7);
  replaced.select(1, 3);

  // When
  const auto set_result = set.perform_accessible_action(
      accessibility::AccessibleAction::set_value, value_of("abcdefgh"));
  const std::string set_text(set.text());
  std::int32_t set_start = -1;
  std::int32_t set_end = -1;
  set.get_selection(&set_start, &set_end);
  set.undo(nullptr);
  const auto wide_result = wide.perform_accessible_action(
      accessibility::AccessibleAction::set_value, value_of("abcd\xC3\xA9"));
  const auto filtered_result = filtered.perform_accessible_action(
      accessibility::AccessibleAction::replace_selected_text, value_of("axb"));
  const auto replaced_result = replaced.perform_accessible_action(
      accessibility::AccessibleAction::replace_selected_text,
      value_of("12345"));
  const std::string replaced_text(replaced.text());
  std::int32_t replaced_start = -1;
  std::int32_t replaced_end = -1;
  replaced.get_selection(&replaced_start, &replaced_end);
  replaced.undo(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(set_result.has_value());
  EXPECT_EQ(set_text, "abcde");
  EXPECT_EQ(set_start, 5);
  EXPECT_EQ(set_end, 5);
  EXPECT_EQ(set.text(), "12");
  EXPECT_TRUE(wide_result.has_value());
  EXPECT_EQ(wide.text(), "abcd");
  EXPECT_TRUE(filtered_result.has_value());
  EXPECT_EQ(filtered.text(), "ab");
  EXPECT_TRUE(replaced_result.has_value());
  EXPECT_EQ(replaced_text, "h1234lo");
  EXPECT_EQ(replaced_start, 5);
  EXPECT_EQ(replaced_end, 5);
  EXPECT_EQ(replaced.text(), "hello");
}

TEST(TextViewLimitsTest, ComposedTextIsTypedUnderTheLimits) {
  // What is tested: Text an input method composes: "xyzw" at the end of
  // "abc" in a view with set_max_bytes(5), then the first byte erased
  // (which ends the composition and keeps its text); "ab\xC3\xA9" ("\xC3\xA9"
  // two bytes) in an empty view with at most 3; "axbx" with
  // disallow_char('x') in an empty view, changed to "axbxc", then a text
  // inserted (which ends the composition), then the input method's stop.
  // Success criteria: The composition shows what could be typed: "abcxy"
  // (the room left, two bytes), and "bcxy" stays when it ends; "ab" (the
  // cut before the two-byte character, not inside it); "ab", then "abc"
  // in place of it, and "-abc" stays after the insertion and the stop.
  // Why it matters: Composed text is typed text. It went into the view
  // past max_bytes() and disallow_char(), and stayed there whenever the
  // composition was ended by a deletion, an insertion, a click or the loss
  // of the focus.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView full({0, 0, 200, 50}, "full", {0, 0, 200, 50});
  full.set_text("abc");
  full.set_max_bytes(5);
  full.select(3, 3);
  widgets::TextView wide({0, 0, 200, 50}, "wide", {0, 0, 200, 50});
  wide.set_max_bytes(3);
  widgets::TextView filtered({0, 0, 200, 50}, "filtered", {0, 0, 200, 50});
  filtered.disallow_char('x');
  Message too_long = composition("xyzw");
  Message two_bytes = composition("ab\xC3\xA9");
  Message disallowed = composition("axbx");
  Message disallowed_longer = composition("axbxc");
  Message stopped = composition("");

  // When
  full.message_received(&too_long);
  const std::string full_composed(full.text());
  full.erase(0, 1);
  wide.message_received(&two_bytes);
  filtered.message_received(&disallowed);
  const std::string filtered_composed(filtered.text());
  filtered.message_received(&disallowed_longer);
  const std::string filtered_changed(filtered.text());
  filtered.insert(0, "-");
  filtered.message_received(&stopped);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(full_composed, "abcxy");
  EXPECT_EQ(full.text(), "bcxy");
  EXPECT_EQ(wide.text(), "ab");
  EXPECT_EQ(filtered_composed, "ab");
  EXPECT_EQ(filtered_changed, "abc");
  EXPECT_EQ(filtered.text(), "-abc");
}

TEST(TextViewLimitsTest, DisallowedCharactersAreCodePoints) {
  // What is tested: Text views with disallow_char(0xE9) (U+00E9, "\xC3\xA9":
  // two bytes of UTF-8) and disallow_char(0x20AC) (U+20AC, "\xE2\x82\xAC":
  // three bytes). Into one "a", U+00E9, U+00E8, U+20AC and "b" are typed;
  // into one "a", U+00E9, "b", U+00E8, U+20AC and "c" are pasted; one gets
  // the same text from assistive technology (set_value). Then views with
  // disallow_char(0xE9) and disallow_char(0xC3), values that are also the
  // first byte of other characters: U+00E8 (C3 A8), U+9000 (E9 80 80),
  // U+00C3 and U+00E9 are typed into one, and U+9000, U+00E8, U+00C3,
  // U+00E9 and a single byte E9 are pasted into the other.
  // Success criteria: U+00E9 and U+20AC are dropped each way in and the rest
  // goes in: "a", U+00E8, "b" typed, and "ab", U+00E8, "c" pasted and set.
  // The values 0xE9 and 0xC3 name U+00E9 and U+00C3 only: U+00E8 and
  // U+9000 are typed and pasted whole, and the single byte E9, which is no
  // UTF-8, stays.
  // Why it matters: disallow_char() takes a code point, but the filter
  // compared bytes: a character above U+007F was never dropped, and a
  // value from 0x80 to 0xFF took single bytes out of other characters
  // (0xE9 the first of every U+9000 to U+9FFF in a paste, leaving bytes
  // that are no UTF-8) or blocked them (0xC3 all of U+00C0 to U+00FF
  // while typing).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const std::string e_acute = "\xC3\xA9";      // U+00E9
  const std::string e_grave = "\xC3\xA8";      // U+00E8
  const std::string a_tilde = "\xC3\x83";      // U+00C3
  const std::string euro = "\xE2\x82\xAC";     // U+20AC
  const std::string retreat = "\xE9\x80\x80";  // U+9000
  const std::string stray = "\xE9";
  const std::string mixed = "a" + e_acute + "b" + e_grave + euro + "c";
  const std::string bytes = retreat + e_grave + a_tilde + e_acute + stray;
  const auto value_of = [](std::string_view text) {
    Message data;
    (void)data.add_string("value", text);
    return data;
  };
  Clipboard clipboard("code-points");
  widgets::TextView source({0, 0, 200, 50}, "source", {0, 0, 200, 50});
  const auto copy = [&source, &clipboard](std::string_view text) {
    source.set_text(text);
    source.select_all();
    source.copy(&clipboard);
  };
  widgets::TextView typed({0, 0, 200, 50}, "typed", {0, 0, 200, 50});
  widgets::TextView pasted({0, 0, 200, 50}, "pasted", {0, 0, 200, 50});
  widgets::TextView set({0, 0, 200, 50}, "set", {0, 0, 200, 50});
  for (widgets::TextView* view : {&typed, &pasted, &set}) {
    view->disallow_char(0xE9);
    view->disallow_char(0x20AC);
  }
  widgets::TextView typed_bytes({0, 0, 200, 50}, "typed", {0, 0, 200, 50});
  widgets::TextView pasted_bytes({0, 0, 200, 50}, "pasted", {0, 0, 200, 50});
  for (widgets::TextView* view : {&typed_bytes, &pasted_bytes}) {
    view->disallow_char(0xE9);
    view->disallow_char(0xC3);
  }

  // When
  for (const std::string& key :
       {std::string("a"), e_acute, e_grave, euro, std::string("b")}) {
    typed.key_down(key);
  }
  copy(mixed);
  pasted.paste(&clipboard);
  const auto set_result = set.perform_accessible_action(
      accessibility::AccessibleAction::set_value, value_of(mixed));
  for (const std::string& key : {e_grave, retreat, a_tilde, e_acute}) {
    typed_bytes.key_down(key);
  }
  copy(bytes);
  pasted_bytes.paste(&clipboard);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(typed.text(), "a" + e_grave + "b");
  EXPECT_EQ(pasted.text(), "ab" + e_grave + "c");
  EXPECT_TRUE(set_result.has_value());
  EXPECT_EQ(set.text(), "ab" + e_grave + "c");
  EXPECT_EQ(typed_bytes.text(), e_grave + retreat);
  EXPECT_EQ(pasted_bytes.text(), retreat + e_grave + stray);
}

TEST(TextViewLimitsTest, RangesOfCodePointsAreDisallowedAndAllowed) {
  // What is tested: Text views that are pasted into. One has
  // disallow_chars(0, 0x10FFFF) and allow_chars('0', '9') and gets "a1",
  // U+00E9, "2", U+20AC, "3". One has disallow_chars('a', 'f'),
  // disallow_chars('g', 'm'), allow_chars('c', 'd') and allow_char('k') and
  // gets "abcdefghijklmn". One has disallow_char('x'),
  // disallow_chars('a', 'z') and allow_chars('a', 'z') and gets "xa". One
  // has disallow_chars('z', 'a') and gets "az".
  // Success criteria: The first holds "123", the second "cdkn", the third
  // "xa" and the fourth "az".
  // Why it matters: disallow_char() names one code point, so "digits
  // only" could not be said: ColorControl disallowed the values 0 to 255
  // without the digits, which as code points lets every character from
  // U+0100 on into its fields. A range must take in the ranges it touches,
  // allowing must split a range, and a range that ends before it starts
  // names nothing.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const std::string e_acute = "\xC3\xA9";   // U+00E9
  const std::string euro = "\xE2\x82\xAC";  // U+20AC
  Clipboard clipboard("code-point-ranges");
  widgets::TextView source({0, 0, 200, 50}, "source", {0, 0, 200, 50});
  const auto paste = [&source, &clipboard](widgets::TextView& view,
                                           std::string_view text) {
    source.set_text(text);
    source.select_all();
    source.copy(&clipboard);
    view.paste(&clipboard);
  };
  widgets::TextView digits({0, 0, 200, 50}, "digits", {0, 0, 200, 50});
  digits.disallow_chars(0, 0x10FFFF);
  digits.allow_chars('0', '9');
  widgets::TextView letters({0, 0, 200, 50}, "letters", {0, 0, 200, 50});
  letters.disallow_chars('a', 'f');
  letters.disallow_chars('g', 'm');
  letters.allow_chars('c', 'd');
  letters.allow_char('k');
  widgets::TextView again({0, 0, 200, 50}, "again", {0, 0, 200, 50});
  again.disallow_char('x');
  again.disallow_chars('a', 'z');
  again.allow_chars('a', 'z');
  widgets::TextView reversed({0, 0, 200, 50}, "reversed", {0, 0, 200, 50});
  reversed.disallow_chars('z', 'a');

  // When
  paste(digits, "a1" + e_acute + "2" + euro + "3");
  paste(letters, "abcdefghijklmn");
  paste(again, "xa");
  paste(reversed, "az");
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(digits.text(), "123");
  EXPECT_EQ(letters.text(), "cdkn");
  EXPECT_EQ(again.text(), "xa");
  EXPECT_EQ(reversed.text(), "az");
}

}  // namespace
