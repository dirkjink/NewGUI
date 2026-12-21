/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// How a TextView takes an input method: text composed inline, and
// compositions that a deletion, a view made read-only or a text field's
// Enter ends or keeps.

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

TEST(TextViewInputMethodTest, InputMethodsComposeInline) {
  // What is tested: After typing "a": an input method's composition
  // "ni", then "nih"; Backspace while composing; the composition
  // confirmed as "日本"; a new composition "x" stopped; a composition "y"
  // ended by the key event of its final text "Y".
  // Success criteria: The composed text stands at the caret in the text
  // and is replaced as it changes; the input method's Backspace leaves
  // the text alone; confirmed, it is typed (the caret after it); stopped,
  // the composition goes; a typed text replaces a composition.
  // Why it matters: Japanese, Chinese and Korean are typed this way, and
  // so are many composed characters (Haiku's B_INPUT_METHOD_EVENT).
  //
  // Given
  RunningText text;
  text.type("a");

  // When / Then
  text.compose("ni");
  EXPECT_EQ(text.ask().text, "ani");
  text.compose("nih");
  const TextState composing = text.ask();
  EXPECT_EQ(composing.text, "anih");
  EXPECT_EQ(composing.start, 4);
  text.key("\x08");
  EXPECT_EQ(text.ask().text, "anih");
  text.compose("\xE6\x97\xA5\xE6\x9C\xAC", true);
  const TextState confirmed = text.ask();
  EXPECT_EQ(confirmed.text, "a\xE6\x97\xA5\xE6\x9C\xAC");
  EXPECT_EQ(confirmed.start, 7);
  text.compose("x");
  EXPECT_EQ(text.ask().text,
            "a\xE6\x97\xA5\xE6\x9C\xAC"
            "x");
  text.compose("");
  EXPECT_EQ(text.ask().text, "a\xE6\x97\xA5\xE6\x9C\xAC");
  text.compose("y");
  text.key("Y");
  EXPECT_EQ(text.ask().text,
            "a\xE6\x97\xA5\xE6\x9C\xAC"
            "Y");
}

TEST(TextViewInputMethodTest, ADeletionWhileComposingEndsTheComposition) {
  // What is tested: "hello world" with the caret after "hello"; an input
  // method composes "ni" there; the application deletes "he"
  // (Delete(0, 2)); the input method sends "nih".
  // Success criteria: The deletion ends the composition and keeps its
  // "ni" as text; "nih" comes as a new composition at the caret: the text
  // is "lloninih world", the user's " world" intact.
  // Why it matters: Open question Q14 of the defect analysis of 2026-11-30: the
  // composition kept its old offsets, so its next update deleted two
  // bytes of the user's text (" w") instead of its own "ni". Undo, Cut
  // and assistive technology delete through erase() as well; insert()
  // already ended the composition.
  //
  // Given
  RunningText text;
  text.type("hello world");
  for (int i = 0; i < 6; i++) {
    text.key(std::string_view("\x1c", 1));
  }
  text.compose("ni");
  const std::string composing = text.ask().text;

  // When
  text.delete_range(0, 2);
  text.compose("nih");

  // Then
  EXPECT_EQ(composing, "helloni world");
  EXPECT_EQ(text.ask().text, "lloninih world");
}

TEST(TextViewInputMethodTest, AViewMadeReadOnlyEndsTheComposition) {
  // What is tested: "abcd" with the caret at 2, where an input method
  // composes "xy"; make_editable(false); then make_editable(true) and the
  // input method's stop.
  // Success criteria: Making the view read-only ends the composition and
  // keeps its text, as losing the focus does: the text is "abxycd", and the
  // stop that comes later takes nothing out.
  // Why it matters: A read-only view ignores the input method's messages,
  // so the composition could neither change nor end: its text stayed marked
  // as composed, and once the view was editable again the next message of
  // the input method deleted it.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView view({0, 0, 200, 50}, "view", {0, 0, 200, 50});
  view.set_text("abcd");
  view.select(2, 2);
  Message composing = composition("xy");
  Message stopped = composition("");

  // When
  view.message_received(&composing);
  view.make_editable(false);
  const std::string read_only(view.text());
  view.make_editable(true);
  view.message_received(&stopped);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(read_only, "abxycd");
  EXPECT_EQ(view.text(), "abxycd");
}

TEST(TextViewInputMethodTest,
     ATextFieldLeavesEnterToAnInputMethodThatComposes) {
  // What is tested: A text field with "ab" and the caret at its end, where
  // an input method composes "xy": Enter while it composes; then the
  // composition stops and Enter is pressed again.
  // Success criteria: The first Enter belongs to the input method: the
  // field does not select its text (the caret stays after "xy"). After the
  // composition, Enter is the field's again and selects all of "ab".
  // Why it matters: Enter commonly confirms a composition. The field took
  // it first, invoked with the uncommitted text and selected it, while the
  // text view behind it leaves the input method's keys alone.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const widgets::TextField field({0, 0, 200, 30}, "field", "", "ab", nullptr);
  widgets::TextView* view = field.text_view();
  view->select(2, 2);
  const std::string enter(1, keys::enter);
  Message composing = composition("xy");
  Message stopped = composition("");
  const auto selection = [view] {
    std::int32_t start = -1;
    std::int32_t end = -1;
    view->get_selection(&start, &end);
    return std::pair{start, end};
  };

  // When
  view->message_received(&composing);
  view->key_down(enter);
  const std::string while_composing(view->text());
  const auto kept = selection();
  view->message_received(&stopped);
  view->key_down(enter);
  const auto selected = selection();
  const std::string after(view->text());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(while_composing, "abxy");
  EXPECT_EQ(kept, (std::pair{4, 4}));
  EXPECT_EQ(after, "ab");
  EXPECT_EQ(selected, (std::pair{0, 2}));
}

}  // namespace
