/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// How a TextView takes an input method: text composed inline, and
// compositions that a deletion, a view made read-only or a text field's
// Enter ends or keeps.

#include "api/text_view_window.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using namespace ngui::test::text_view;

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
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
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
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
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

  // Then
  EXPECT_EQ(while_composing, "abxy");
  EXPECT_EQ(kept, (std::pair{4, 4}));
  EXPECT_EQ(after, "ab");
  EXPECT_EQ(selected, (std::pair{0, 2}));
}

TEST(TextViewInputMethodTest, UndoTakesOutAKeptComposition) {
  // What is tested: "abc" typed, the caret at its beginning, where an input
  //   method composes "X"; a click behind the text ends the composition, whose
  //   text stays; undo, then undo again (redo). In a view of its own: "abc"
  //   typed, then "XY" composed, and undo while it is composed; and "XY"
  //   composed before the "c" of "abc", then Clear of the "c", selected.
  // Success criteria: The first undo gives "abc", the second "Xabc". Undo
  //   while composing ends the composition and takes out all that was typed in
  //   a row. Clear is a step of its own: undone, the "c" is back.
  // Why it matters: The kept text was in no undo step, so undo took out the
  //   three bytes where "abc" had begun, "Xab" (defect analysis
  //   2026-12-23T20-33-14, finding 7).
  //
  // Given
  RunningText running;
  running.type("abc");
  running.key(std::string(1, keys::home));
  running.compose("X");
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  widgets::TextView view({0, 0, 200, 50}, "view", {0, 0, 200, 50});
  for (const char* typed : {"a", "b", "c"}) {
    view.key_down(typed);
  }
  Message composing = composition("XY");
  widgets::TextView cleared({0, 0, 200, 50}, "cleared", {0, 0, 200, 50});
  cleared.set_text("abc");
  cleared.select(2, 2);

  // When
  running.click({150, 15});
  const std::string kept = running.ask().text;
  running.send(Message(msg_undo));
  const std::string undone = running.ask().text;
  running.send(Message(msg_undo));
  const std::string redone = running.ask().text;
  view.message_received(&composing);
  const std::string composed(view.text());
  view.undo(nullptr);
  const std::string undone_composing(view.text());
  cleared.message_received(&composing);
  cleared.select(4, 5);
  cleared.clear();
  const std::string without_c(cleared.text());
  cleared.undo(nullptr);

  // Then
  EXPECT_EQ(kept, "Xabc");
  EXPECT_EQ(undone, "abc");
  EXPECT_EQ(redone, "Xabc");
  EXPECT_EQ(composed, "abcXY");
  EXPECT_EQ(undone_composing, "");
  EXPECT_EQ(without_c, "abXY");
  EXPECT_EQ(cleared.text(), "abXYc");
}

TEST(TextViewInputMethodTest, AMouseSelectionEndsWithTheWindowsActivation) {
  // What is tested: "hello world" in a window, pressed at its start and moved
  //   to the right; the window deactivated; the mouse moved further.
  // Success criteria: What was selected at the deactivation stays, and the
  //   later move does not change it.
  // Why it matters: Whether the release still arrives in an inactive window is
  //   up to the platform; without it the selection followed a mouse whose
  //   button nobody held (defect analysis 2026-12-23T20-33-14, finding 28).
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 300, 200}, "text");
  auto* view = dynamic_cast<widgets::TextView*>(
      window.add_child(std::make_unique<widgets::TextView>(
          gfx::Rect{0, 0, 200, 50}, "view", gfx::Rect{0, 0, 200, 50})));
  view->set_text("hello world");
  const auto selection = [view] {
    std::int32_t start = -1;
    std::int32_t end = -1;
    view->get_selection(&start, &end);
    return std::pair{start, end};
  };

  // When
  view->mouse_down({1, 5});
  view->mouse_moved({22, 5}, MouseTransit::inside, nullptr);
  const auto selected = selection();
  Message deactivated(msg_window_activated);
  (void)deactivated.add_bool("active", false);
  window.dispatch_message(&deactivated, &window);
  view->mouse_moved({60, 5}, MouseTransit::inside, nullptr);

  // Then
  EXPECT_EQ(selected.first, 0);
  EXPECT_GT(selected.second, 0);
  EXPECT_EQ(selection(), selected);
}

TEST(TextViewInputMethodTest, ACompositionReplacesTheSelection) {
  // What is tested: "abcde" with "bcd" selected, where an input method
  //   composes "x", then "xy", and confirms "Z"; undone and done again. The
  //   same with a composition that is canceled, one that a click elsewhere
  //   keeps, and in a view that holds no more than the five bytes.
  // Success criteria: The composed text stands in place of "bcd", which one
  //   undo brings back in each case, selected; redo gives the text again. In
  //   the full view the three bytes that go make room for "xy".
  // Why it matters: Typing replaces the selection, and so must a text that is
  //   composed; it was put in front of the selected text, which stayed (defect
  //   analysis 2026-12-23T20-33-14, finding 26).
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  const auto selected_view = [] {
    auto view = std::make_unique<widgets::TextView>(
        gfx::Rect{0, 0, 200, 50}, "view", gfx::Rect{0, 0, 200, 50});
    view->set_text("abcde");
    view->select(1, 4);
    return view;
  };
  const auto selection = [](const widgets::TextView& view) {
    std::int32_t start = -1;
    std::int32_t end = -1;
    view.get_selection(&start, &end);
    return std::pair{start, end};
  };
  Message first = composition("x");
  Message second = composition("xy");
  Message stopped = composition("");
  Message confirmed(msg_input_method_event);
  (void)confirmed.add_int32("be:opcode", input_method_changed);
  (void)confirmed.add_string("be:string", "Z");
  (void)confirmed.add_bool("be:confirmed", true);

  // When
  const auto typed = selected_view();
  typed->message_received(&first);
  const std::string composed(typed->text());
  typed->message_received(&second);
  const std::string composed_more(typed->text());
  typed->message_received(&confirmed);
  const std::string after(typed->text());
  typed->undo(nullptr);
  const std::string undone(typed->text());
  const auto undone_selection = selection(*typed);
  typed->undo(nullptr);
  const std::string redone(typed->text());

  const auto canceled = selected_view();
  canceled->message_received(&first);
  canceled->message_received(&stopped);
  const std::string without(canceled->text());
  canceled->undo(nullptr);

  const auto kept = selected_view();
  kept->message_received(&second);
  kept->select(0, 0);
  const std::string kept_text(kept->text());
  kept->undo(nullptr);

  const auto full = selected_view();
  full->set_max_bytes(5);
  full->message_received(&second);

  // Then
  EXPECT_EQ(composed, "axe");
  EXPECT_EQ(composed_more, "axye");
  EXPECT_EQ(after, "aZe");
  EXPECT_EQ(undone, "abcde");
  EXPECT_EQ(undone_selection, (std::pair{1, 4}));
  EXPECT_EQ(redone, "aZe");
  EXPECT_EQ(without, "ae");
  EXPECT_EQ(canceled->text(), "abcde");
  EXPECT_EQ(selection(*canceled), (std::pair{1, 4}));
  EXPECT_EQ(kept_text, "axye");
  EXPECT_EQ(kept->text(), "abcde");
  EXPECT_EQ(full->text(), "axye");
}

}  // namespace
