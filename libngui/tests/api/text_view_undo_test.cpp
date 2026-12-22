/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Undo, redo and the clipboard of a TextView: the steps it records and
// takes back, cut, copy and paste with and without a clipboard, and
// hooks that replace the text while a step is undone or an input
// method composes.

#include "api/text_view_fixed.hpp"
#include "support/bytes.hpp"
#include "support/fake_platform.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/text/font.hpp>
#include <libngui/widgets/text_view.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using namespace ngui::test::text_view_api;

// The "text/plain" of \a clipboard.
std::string clipboard_text(Clipboard& clipboard) {
  std::string text;
  if (clipboard.lock()) {
    if (auto data = clipboard.data()->find_data("text/plain", TypeCode::mime)) {
      text.assign(ngui::test::byte_pointer<char>(data->data()), data->size());
    }
    clipboard.unlock();
  }
  return text;
}

TEST(TextViewUndoTest, CutAndClearAreUndoneAndRedone) {
  // What is tested: With a clipboard of the test's own: "Hello world" with
  //   "Hello " cut; undo(); undo() again; then "world" selected and
  //   clear()ed; undo(); undo() again; undo_state() along the way.
  // Success criteria: The cut puts "Hello " on the clipboard; undo brings
  //   it back, the second undo (redo) cuts it again and puts it on the
  //   clipboard once more. clear() deletes without the clipboard, which
  //   still holds the redone cut's "Hello "; its undo
  //   state is UndoState::clear; undo brings "world" back, redo deletes it.
  // Why it matters: Undo and redo of Cut and Clear are menu items of every
  //   editor (Haiku's CutUndoBuffer, ClearUndoBuffer).
  //
  // Given
  const FixedText fixed;
  Clipboard clipboard("text-view-api-cut");
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("Hello world");
  view.select(0, 6);

  // When
  view.cut(&clipboard);
  const std::string cut(view.text());
  const std::string on_clipboard = clipboard_text(clipboard);
  if (clipboard.lock()) {
    (void)clipboard.clear();
    (void)clipboard.commit();
    clipboard.unlock();
  }
  view.undo(&clipboard);
  const std::string undone(view.text());
  view.undo(&clipboard);
  const std::string redone(view.text());
  const std::string cut_again = clipboard_text(clipboard);
  view.select(0, 5);
  view.clear();
  const std::string cleared(view.text());
  const std::string after_clear = clipboard_text(clipboard);
  bool is_redo = true;
  const widgets::UndoState state = view.undo_state(&is_redo);
  view.undo(&clipboard);
  const std::string clear_undone(view.text());
  bool after_undo = false;
  (void)view.undo_state(&after_undo);
  view.undo(&clipboard);
  const std::string clear_redone(view.text());

  // Then
  EXPECT_EQ(cut, "world");
  EXPECT_EQ(on_clipboard, "Hello ");
  EXPECT_EQ(undone, "Hello world");
  EXPECT_EQ(redone, "world");
  EXPECT_EQ(cut_again, "Hello ");
  EXPECT_EQ(cleared, "");
  EXPECT_EQ(after_clear, "Hello ");
  EXPECT_EQ(state, widgets::UndoState::clear);
  EXPECT_FALSE(is_redo);
  EXPECT_EQ(clear_undone, "world");
  EXPECT_TRUE(after_undo);
  EXPECT_EQ(clear_redone, "");
}

TEST(TextViewUndoTest, UndoLeavesTheSelectionHaikuLeaves) {
  // What is tested: "Hello world" with "Hello" selected: pasted over with
  // "Bye", cut, and cleared; each undone.
  // Success criteria: Undoing the paste selects "Hello" again, (0, 5); undoing
  // the cut and the clear leaves the caret at 0 with nothing selected.
  // Why it matters: The difference is Haiku's, and undo() documents it: a
  // program that goes on with the selection after an undo relies on it.
  //
  // Given
  const FixedText fixed;
  Clipboard clipboard("text-view-undo-selection");
  widgets::TextView source({0, 0, 200, 100}, "source", {0, 0, 200, 100});
  source.set_text("Bye");
  source.select_all();
  source.copy(&clipboard);
  const auto selection_after = [&](const auto& change) {
    widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
    view.set_text("Hello world");
    view.select(0, 5);
    change(view);
    EXPECT_NE(view.text(), "Hello world");
    view.undo(&clipboard);
    EXPECT_EQ(view.text(), "Hello world");
    return selection(view);
  };

  // When
  const auto pasted =
      selection_after([&](widgets::TextView& view) { view.paste(&clipboard); });
  const auto cleared =
      selection_after([](widgets::TextView& view) { view.clear(); });
  const auto cut =
      selection_after([&](widgets::TextView& view) { view.cut(&clipboard); });

  // Then
  EXPECT_EQ(pasted, std::pair(0, 5));
  EXPECT_EQ(cut, std::pair(0, 0));
  EXPECT_EQ(cleared, std::pair(0, 0));
}

TEST(TextViewUndoTest, ANewTextForgetsTheRecordedStep) {
  // What is tested: A text view with "Hello world" whose "Hello " is
  //   clear()ed, then set_text("abc"), then undo(); undo_state() after
  //   clear() and after set_text(). Then "b" is clear()ed and undone.
  // Success criteria: undo_state() is UndoState::clear after clear() and
  //   UndoState::unavailable after set_text(); undo() leaves "abc". The
  //   later clear() is recorded and undone again ("abc").
  // Why it matters: The recorded step holds offsets and text of the old
  //   content. Undo after set_text() put "Hello " into the new text, which
  //   a text field showed after the program replaced its value.
  //
  // Given
  const FixedText fixed;
  Clipboard clipboard("text-view-api-new-text");
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("Hello world");
  view.select(0, 6);
  view.clear();
  const widgets::UndoState recorded = view.undo_state(nullptr);

  // When
  view.set_text("abc");
  const widgets::UndoState after_set = view.undo_state(nullptr);
  view.undo(&clipboard);
  const std::string after_undo(view.text());
  view.select(1, 2);
  view.clear();
  const std::string cleared(view.text());
  view.undo(&clipboard);
  const std::string undone(view.text());

  // Then
  EXPECT_EQ(recorded, widgets::UndoState::clear);
  EXPECT_EQ(after_set, widgets::UndoState::unavailable);
  EXPECT_EQ(after_undo, "abc");
  EXPECT_EQ(cleared, "ac");
  EXPECT_EQ(undone, "abc");
}

TEST(TextViewUndoTest, WithoutUndoNothingIsRecorded) {
  // What is tested: set_does_undo(false) on a text view with "abc", then
  //   clear() of "b", cut() of "c" and undo(); does_undo() before and
  //   after; set_does_undo(false) twice and set_does_undo(true) again.
  // Success criteria: does_undo() is true by default and false after;
  //   undo_state() is unavailable and writes false to an is_redo preset
  //   to true; undo() changes nothing ("a" stays);
  //   switching it on again records anew (does_undo() true, state still
  //   unavailable until the next change).
  // Why it matters: Applications switch undo off for views whose changes
  //   they undo themselves (Haiku's SetDoesUndo()).
  //
  // Given
  const FixedText fixed;
  Clipboard clipboard("text-view-api-no-undo");
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("abc");
  const bool by_default = view.does_undo();

  // When
  view.set_does_undo(false);
  view.set_does_undo(false);
  view.select(1, 2);
  view.clear();
  view.select(1, 2);
  view.cut(&clipboard);
  view.undo(&clipboard);
  const std::string after_undo(view.text());
  const bool off = view.does_undo();
  bool off_redo = true;
  const widgets::UndoState off_state = view.undo_state(&off_redo);
  view.set_does_undo(true);

  // Then
  EXPECT_TRUE(by_default);
  EXPECT_FALSE(off);
  EXPECT_EQ(off_state, widgets::UndoState::unavailable);
  EXPECT_FALSE(off_redo);
  EXPECT_EQ(after_undo, "a");
  EXPECT_TRUE(view.does_undo());
  EXPECT_EQ(view.undo_state(nullptr), widgets::UndoState::unavailable);
}

TEST(TextViewUndoTest, OnlyAnEditableViewTakesTheClipboard) {
  // What is tested: accepts_paste() with a clipboard holding "text/plain",
  //   one holding only other data, and nullptr; then the view made
  //   read-only (make_editable(false)): accepts_paste(), cut() and paste()
  //   of a selection.
  // Success criteria: An editable view accepts text, not other data and no
  //   clipboard. A read-only view accepts nothing; cut() leaves the text
  //   and the clipboard as they were, paste() changes nothing.
  // Why it matters: Menus enable Paste by accepts_paste(); a label made of
  //   a text view must not be edited through the clipboard.
  //
  // Given
  const FixedText fixed;
  Clipboard text_clipboard("text-view-api-text");
  Clipboard image_clipboard("text-view-api-image");
  if (text_clipboard.lock()) {
    (void)text_clipboard.clear();
    const std::string pasted = "zz";
    (void)text_clipboard.data()->add_data(
        "text/plain", TypeCode::mime,
        std::as_bytes(std::span(pasted.data(), pasted.size())));
    (void)text_clipboard.commit();
    text_clipboard.unlock();
  }
  if (image_clipboard.lock()) {
    (void)image_clipboard.clear();
    const std::string png = "PNG";
    (void)image_clipboard.data()->add_data(
        "image/png", TypeCode::mime,
        std::as_bytes(std::span(png.data(), png.size())));
    (void)image_clipboard.commit();
    image_clipboard.unlock();
  }
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("abc");

  // When
  const bool text = view.accepts_paste(&text_clipboard);
  const bool image = view.accepts_paste(&image_clipboard);
  const bool none = view.accepts_paste(nullptr);
  view.make_editable(false);
  const bool read_only = view.accepts_paste(&text_clipboard);
  view.select(0, 3);
  view.cut(&text_clipboard);
  view.paste(&text_clipboard);

  // Then
  EXPECT_TRUE(text);
  EXPECT_FALSE(image);
  EXPECT_FALSE(none);
  EXPECT_FALSE(read_only);
  EXPECT_EQ(view.text(), "abc");
  EXPECT_EQ(clipboard_text(text_clipboard), "zz");
}

TEST(TextViewUndoTest, UndoWithNothingToUndoChangesNothing) {
  // What is tested: A new text view with "abc" (set_text() records
  //   nothing): undo() twice; undo_state() after each.
  // Success criteria: The text stays "abc"; after each undo the state is
  //   unavailable and no redo: an undo of nothing records nothing to redo.
  // Why it matters: Edit ▸ Undo may be chosen before any change.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("abc");

  // When
  view.undo(nullptr);
  const std::string once(view.text());
  bool once_redo = true;
  const widgets::UndoState once_state = view.undo_state(&once_redo);
  view.undo(nullptr);
  bool is_redo = true;
  const widgets::UndoState state = view.undo_state(&is_redo);

  // Then
  EXPECT_EQ(once, "abc");
  EXPECT_EQ(once_state, widgets::UndoState::unavailable);
  EXPECT_FALSE(once_redo);
  EXPECT_EQ(view.text(), "abc");
  EXPECT_EQ(state, widgets::UndoState::unavailable);
  EXPECT_FALSE(is_redo);
}

TEST(TextViewUndoTest, UndoRightAfterItIsSwitchedOnChangesNothing) {
  // What is tested: A text view without undo and with "abcdef", "bc"
  //   selected: set_does_undo(true), then undo() at once.
  // Success criteria: The text stays "abcdef" and "bc" stays selected; the
  //   state is unavailable and no redo.
  // Why it matters: The record that stands for "nothing to undo" kept the
  //   selection of the moment undo was switched on, and undo() inserted it
  //   a second time ("abcbcdef").
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_does_undo(false);
  view.set_text("abcdef");
  view.select(1, 3);

  // When
  view.set_does_undo(true);
  view.undo(nullptr);
  bool is_redo = true;
  const widgets::UndoState state = view.undo_state(&is_redo);

  // Then
  EXPECT_EQ(view.text(), "abcdef");
  EXPECT_EQ(selection(view), (std::pair{1, 3}));
  EXPECT_EQ(state, widgets::UndoState::unavailable);
  EXPECT_FALSE(is_redo);
}

TEST(TextViewUndoTest, AKeyAfterAnUndoneStepBeginsAStepOfItsOwn) {
  // What is tested: "0123456789" with the caret at 5: Delete, undo(),
  //   Backspace, undo(), undo(). The same text in a second view: Delete,
  //   undo(), "x" typed, undo(), undo().
  // Success criteria: After the undone Delete, Backspace removes the "4"
  //   ("012356789"); its undo brings the whole text back and is no redo,
  //   the next one redoes it ("012356789"). The typed "x" likewise:
  //   "01234x56789", the whole text, "01234x56789".
  // Why it matters: Only Delete began a new step after an undo. Backspace
  //   and a typed character went into the undone step, whose next undo ran
  //   as a redo: the first sequence ended with "012345789", the "6" that
  //   nobody had touched gone for good.
  //
  // Given
  const FixedText fixed;
  const std::string del(1, keys::del);
  const std::string backspace(1, keys::backspace);
  widgets::TextView erased({0, 0, 200, 100}, "erased", {0, 0, 200, 100});
  erased.set_text("0123456789");
  erased.select(5, 5);
  widgets::TextView typed({0, 0, 200, 100}, "typed", {0, 0, 200, 100});
  typed.set_text("0123456789");
  typed.select(5, 5);

  // When
  erased.key_down(del);
  erased.undo(nullptr);
  erased.key_down(backspace);
  const std::string after_backspace(erased.text());
  bool backspace_is_redo = true;
  (void)erased.undo_state(&backspace_is_redo);
  erased.undo(nullptr);
  const std::string backspace_undone(erased.text());
  erased.undo(nullptr);
  const std::string backspace_redone(erased.text());
  typed.key_down(del);
  typed.undo(nullptr);
  typed.key_down("x");
  const std::string after_typing(typed.text());
  bool typing_is_redo = true;
  (void)typed.undo_state(&typing_is_redo);
  typed.undo(nullptr);
  const std::string typing_undone(typed.text());
  typed.undo(nullptr);
  const std::string typing_redone(typed.text());

  // Then
  EXPECT_EQ(after_backspace, "012356789");
  EXPECT_FALSE(backspace_is_redo);
  EXPECT_EQ(backspace_undone, "0123456789");
  EXPECT_EQ(backspace_redone, "012356789");
  EXPECT_EQ(after_typing, "01234x56789");
  EXPECT_FALSE(typing_is_redo);
  EXPECT_EQ(typing_undone, "0123456789");
  EXPECT_EQ(typing_redone, "01234x56789");
}

TEST(TextViewUndoTest, UndoRestoresATextLongerThanTheLimit) {
  // What is tested: Text views with set_max_bytes(5) and the text
  //   "0123456789" (set_text() is not limited). In one, all is selected and
  //   "x" typed, then undo() twice; in one, "23456789" is cut to a clipboard
  //   of the test's own, then undo(); in one, all is selected and "XYZ"
  //   pasted, then undo().
  // Success criteria: The typing leaves "x", the cut "01", the paste "XYZ".
  //   Each undo brings all ten bytes back; the second undo of the typing
  //   redoes it ("x").
  // Why it matters: Undo put the text back through the same limit as
  //   typing, which refused it: the view was empty after the undo and the
  //   text lost.
  //
  // Given
  const FixedText fixed;
  Clipboard clipboard("text-view-api-undo-limit");
  const std::string_view digits = "0123456789";
  widgets::TextView typed({0, 0, 200, 100}, "typed", {0, 0, 200, 100});
  typed.set_max_bytes(5);
  typed.set_text(digits);
  typed.select_all();
  widgets::TextView cut({0, 0, 200, 100}, "cut", {0, 0, 200, 100});
  cut.set_max_bytes(5);
  cut.set_text(digits);
  cut.select(2, 10);
  widgets::TextView source({0, 0, 200, 100}, "source", {0, 0, 200, 100});
  source.set_text("XYZ");
  source.select_all();
  widgets::TextView pasted({0, 0, 200, 100}, "pasted", {0, 0, 200, 100});
  pasted.set_max_bytes(5);
  pasted.set_text(digits);
  pasted.select_all();

  // When
  typed.key_down("x");
  const std::string after_typing(typed.text());
  typed.undo(nullptr);
  const std::string typing_undone(typed.text());
  typed.undo(nullptr);
  const std::string typing_redone(typed.text());
  cut.cut(&clipboard);
  const std::string after_cut(cut.text());
  cut.undo(&clipboard);
  source.copy(&clipboard);
  pasted.paste(&clipboard);
  const std::string after_paste(pasted.text());
  pasted.undo(&clipboard);

  // Then
  EXPECT_EQ(after_typing, "x");
  EXPECT_EQ(typing_undone, digits);
  EXPECT_EQ(typing_redone, "x");
  EXPECT_EQ(after_cut, "01");
  EXPECT_EQ(cut.text(), digits);
  EXPECT_EQ(after_paste, "XYZ");
  EXPECT_EQ(pasted.text(), digits);
}

TEST(TextViewUndoTest, UndoTakesTheIndentOfANewLineOutToo) {
  // What is tested: With set_autoindent(true): Enter at the end of "  ab",
  //   then undo() twice. In a second view with set_max_bytes(5), where the
  //   line break fits and the indent does not: Enter at the end of "  ab",
  //   then undo().
  // Success criteria: Enter gives "  ab\n  "; undo takes the line break and
  //   the indent out ("  ab"), the second undo puts both back. In the
  //   limited view Enter gives "  ab\n" (no indent), and undo "  ab".
  // Why it matters: The undo step counted the typed line break only; undo
  //   left the indent behind ("  ab  ").
  //
  // Given
  const FixedText fixed;
  const std::string enter(1, keys::enter);
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_autoindent(true);
  view.set_text("  ab");
  view.select(4, 4);
  widgets::TextView limited({0, 0, 200, 100}, "limited", {0, 0, 200, 100});
  limited.set_autoindent(true);
  limited.set_max_bytes(5);
  limited.set_text("  ab");
  limited.select(4, 4);

  // When
  view.key_down(enter);
  const std::string indented(view.text());
  view.undo(nullptr);
  const std::string undone(view.text());
  view.undo(nullptr);
  const std::string redone(view.text());
  limited.key_down(enter);
  const std::string without_indent(limited.text());
  limited.undo(nullptr);

  // Then
  EXPECT_EQ(indented, "  ab\n  ");
  EXPECT_EQ(undone, "  ab");
  EXPECT_EQ(redone, "  ab\n  ");
  EXPECT_EQ(without_indent, "  ab\n");
  EXPECT_EQ(limited.text(), "  ab");
}

TEST(TextViewUndoTest, StyledCutAndPasteAreRedoneWithTheirStyles) {
  // What is tested: A stylable text view with "red blue", "red" in red:
  //   "red" cut to a clipboard of the test's own, undone and redone; then
  //   pasted at the start (the clipboard now holds red "red"), undone and
  //   redone.
  // Success criteria: The redone cut puts the runs on the clipboard as
  //   well ("application/x-vnd.Be-text_run_array"); the redone paste
  //   inserts "red" in red again ("red blue" with byte 1 red).
  // Why it matters: Redo must restore styled text as it was, not as plain
  //   text (Haiku's CutUndoBuffer and PasteUndoBuffer keep the runs).
  //
  // Given
  const FixedText fixed;
  Clipboard clipboard("text-view-api-styled");
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_stylable(true);
  view.set_text("red blue");
  const gfx::Color red{1, 0, 0, 1};
  view.set_font_and_color(0, 3, nullptr, text::font_all, &red);
  view.select(0, 3);

  // When
  view.cut(&clipboard);
  view.undo(&clipboard);
  if (clipboard.lock()) {
    (void)clipboard.clear();
    (void)clipboard.commit();
    clipboard.unlock();
  }
  view.undo(&clipboard);
  bool has_runs = false;
  if (clipboard.lock()) {
    has_runs = clipboard.data()->has_data("application/x-vnd.Be-text_run_array",
                                          TypeCode::mime);
    clipboard.unlock();
  }
  const std::string cut(view.text());
  view.select(0, 0);
  view.paste(&clipboard);
  view.undo(&clipboard);
  const std::string paste_undone(view.text());
  view.undo(&clipboard);
  gfx::Color color{0, 0, 0, 0};
  view.get_font_and_color(1, nullptr, &color);

  // Then
  EXPECT_EQ(cut, " blue");
  EXPECT_TRUE(has_runs);
  EXPECT_EQ(paste_undone, " blue");
  EXPECT_EQ(view.text(), "red blue");
  EXPECT_EQ(color, red);
}

TEST(TextViewUndoTest, ACutIsRedoneOnlyWithAClipboard) {
  // What is tested: "Hello world" with "Hello " cut to a clipboard of the
  //   test's own, which then gets "zz" from another view; undo(nullptr);
  //   undo(nullptr) again, which would redo the cut; undo() with the
  //   clipboard. Then cut(), copy() and paste() with nullptr.
  // Success criteria: The first undo(nullptr) brings the text back: undoing
  //   a cut does not use the clipboard. Redoing it does: without assertions
  //   undo(nullptr) redoes nothing, the text stays, the step is still a cut
  //   to redo and the clipboard keeps "zz"; with the clipboard the cut is
  //   redone and "Hello " is on it again. cut(), copy() and paste() without
  //   a clipboard change nothing. With assertions each of these calls stops
  //   the program (ADR-138).
  // Why it matters: undo(nullptr) is how callers undo typing; the second
  //   one after a cut dereferenced the null pointer, and the three clipboard
  //   functions did so at once.
  //
  // Given
  const FixedText fixed;
  Clipboard clipboard("text-view-api-redo-cut");
  widgets::TextView other({0, 0, 200, 100}, "other", {0, 0, 200, 100});
  other.set_text("zz");
  other.select_all();
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("Hello world");
  view.select(0, 6);
  view.cut(&clipboard);
  other.copy(&clipboard);

  // When
  view.undo(nullptr);
  const std::string undone(view.text());

  // Then
  EXPECT_EQ(undone, "Hello world");
#ifdef NDEBUG
  view.undo(nullptr);
  const std::string refused(view.text());
  bool is_redo = false;
  const widgets::UndoState state = view.undo_state(&is_redo);
  const std::string kept = clipboard_text(clipboard);
  view.undo(&clipboard);
  const std::string redone(view.text());
  const std::string cut_again = clipboard_text(clipboard);
  view.select(0, 2);
  view.cut(nullptr);
  view.copy(nullptr);
  view.paste(nullptr);

  EXPECT_EQ(refused, "Hello world");
  EXPECT_EQ(state, widgets::UndoState::cut);
  EXPECT_TRUE(is_redo);
  EXPECT_EQ(kept, "zz");
  EXPECT_EQ(redone, "world");
  EXPECT_EQ(cut_again, "Hello ");
  EXPECT_EQ(view.text(), "world");
  EXPECT_EQ(selection(view), std::pair(0, 2));
  EXPECT_EQ(clipboard_text(clipboard), "Hello ");
#else
  EXPECT_DEATH(view.undo(nullptr), "redo a cut");
  EXPECT_DEATH(view.cut(nullptr), "cut\\(nullptr\\)");
  EXPECT_DEATH(view.copy(nullptr), "copy\\(nullptr\\)");
  EXPECT_DEATH(view.paste(nullptr), "paste\\(nullptr\\)");
#endif
}

TEST(TextViewUndoTest, CopyAndCutWithoutASelectionChangeNothing) {
  // What is tested: A clipboard of the test's own holding "keep"; a text
  //   view with "abcdef" whose "ab" was clear()ed (a step to undo), the
  //   caret at 2 and nothing selected: copy(), cut() and clear(); then
  //   undo().
  // Success criteria: The clipboard still holds "keep", the text stays
  //   "cdef", the recorded step is still the clear, and undo() brings "ab"
  //   back.
  // Why it matters: Copy without a selection emptied the clipboard, so
  //   Command+C at a bare caret lost what the user had copied; cut() and
  //   clear() of nothing replaced the step undo() would have taken back.
  //
  // Given
  const FixedText fixed;
  Clipboard clipboard("text-view-api-empty-selection");
  widgets::TextView other({0, 0, 200, 100}, "other", {0, 0, 200, 100});
  other.set_text("keep");
  other.select_all();
  other.copy(&clipboard);
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("abcdef");
  view.select(0, 2);
  view.clear();
  view.select(2, 2);

  // When
  view.copy(&clipboard);
  const std::string after_copy = clipboard_text(clipboard);
  view.cut(&clipboard);
  const std::string after_cut = clipboard_text(clipboard);
  view.clear();
  const std::string text(view.text());
  const widgets::UndoState state = view.undo_state(nullptr);
  view.undo(&clipboard);

  // Then
  EXPECT_EQ(after_copy, "keep");
  EXPECT_EQ(after_cut, "keep");
  EXPECT_EQ(text, "cdef");
  EXPECT_EQ(state, widgets::UndoState::clear);
  EXPECT_EQ(view.text(), "abcdef");
}

// A platform whose window system refuses the clipboard.
class RefusingPlatform : public test::FakePlatform {
 public:
  std::expected<void, Error> set_clipboard(
      const platform::extension::ClipboardData& /*data*/) override {
    return failure(ErrorCode::io_error, "the window system refused");
  }
  [[nodiscard]] std::expected<platform::extension::ClipboardData, Error>
  clipboard() const override {
    return platform::extension::ClipboardData{};
  }
};

TEST(TextViewUndoTest, ACutThatCannotReachTheClipboardKeepsTheText) {
  // What is tested: On a platform whose window system refuses the
  //   clipboard: "Hello world" whose "Hello " was clear()ed and undone (a
  //   step to redo), then "world" selected and cut() to the system
  //   clipboard. Then "Hello " cut to a clipboard of the test's own and
  //   undone, and the cut redone with the system clipboard.
  // Success criteria: The refused cut leaves "Hello world" with "world"
  //   selected, and the recorded step is still the clear to redo. The cut
  //   to the working clipboard is redone only where the clipboard takes it:
  //   with the refusing one the text stays "Hello world" and the step stays
  //   a cut to redo.
  // Why it matters: cut() erased the selection although the commit had
  //   failed: the text was neither in the view nor on the clipboard.
  //
  // Given
  const FixedText fixed;
  Application app("application/x-vnd.ngui-text-view-api-test");
  app.set_pulse_rate(Clock::Time::zero());
  ASSERT_TRUE(app.use_platform(std::make_unique<RefusingPlatform>()));
  std::thread runner([&app] { (void)app.run(); });
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (platform::extension::current() == nullptr &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  Clipboard working("text-view-api-refused-cut");
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("Hello world");
  view.select(0, 6);
  view.clear();
  view.undo(nullptr);
  view.select(6, 11);

  // When
  view.cut(&Clipboard::system());
  const std::string after_cut(view.text());
  const auto selected = selection(view);
  bool is_redo = false;
  const widgets::UndoState state = view.undo_state(&is_redo);
  view.select(0, 6);
  view.cut(&working);
  view.undo(&working);
  view.undo(&Clipboard::system());
  const std::string after_redo(view.text());
  bool cut_is_redo = false;
  const widgets::UndoState cut_state = view.undo_state(&cut_is_redo);

  (void)app_messenger().send_message(msg_quit_requested);
  runner.join();

  // Then
  EXPECT_EQ(after_cut, "Hello world");
  EXPECT_EQ(selected, (std::pair{6, 11}));
  EXPECT_EQ(state, widgets::UndoState::clear);
  EXPECT_TRUE(is_redo);
  EXPECT_EQ(after_redo, "Hello world");
  EXPECT_EQ(cut_state, widgets::UndoState::cut);
  EXPECT_TRUE(cut_is_redo);
}

// A text view whose delete_text() hook replaces the whole text once after
// replace_on_next_deletion(): an application that answers a deletion with
// set_text().
class Replacing : public widgets::TextView {
 public:
  using TextView::TextView;

  void replace_on_next_deletion() { armed_ = true; }

 protected:
  void delete_text(std::int32_t from_offset, std::int32_t to_offset) override {
    TextView::delete_text(from_offset, to_offset);
    if (armed_) {
      armed_ = false;
      set_text("fresh");
    }
  }

 private:
  bool armed_ = false;
};

TEST(TextViewUndoTest, AHookMayReplaceTheTextWhileAStepIsUndone) {
  // What is tested: A text view whose delete_text() hook calls set_text()
  //   once: "abc" with "d" typed at its end, then undo(), which deletes the
  //   "d" through the hook.
  // Success criteria: The text is what the hook set ("fresh"), nothing of
  //   the undone step is put into it, and there is nothing to undo
  //   (unavailable, no redo).
  // Why it matters: set_text() replaces the recorded step. The step that
  //   was replaying was destroyed under its own feet and went on reading
  //   its text and offsets from freed memory.
  //
  // Given
  const FixedText fixed;
  Replacing view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("abc");
  view.select(3, 3);
  view.key_down("d");
  const std::string typed(view.text());

  // When
  view.replace_on_next_deletion();
  view.undo(nullptr);
  bool is_redo = true;
  const widgets::UndoState state = view.undo_state(&is_redo);

  // Then
  EXPECT_EQ(typed, "abcd");
  EXPECT_EQ(view.text(), "fresh");
  EXPECT_EQ(state, widgets::UndoState::unavailable);
  EXPECT_FALSE(is_redo);
}

// An input method's message with the text it composes and the start of the
// selection in it, without its end, or the one that stops the composition for
// no text.
Message composition_without_end(std::string_view text) {
  Message message(msg_input_method_event);
  if (text.empty()) {
    (void)message.add_int32("be:opcode", input_method_stopped);
  } else {
    (void)message.add_int32("be:opcode", input_method_changed);
    (void)message.add_string("be:string", text);
    (void)message.add_bool("be:confirmed", false);
    (void)message.add_int32("be:selection", 0);
  }
  return message;
}

TEST(TextViewUndoTest, AHookMayReplaceTheTextWhileAnInputMethodComposes) {
  // What is tested: Text views whose delete_text() hook calls set_text()
  //   once, each with "ab" and an input method composing "xy" at the start.
  //   In one the composition changes to "xyz", which deletes "xy" through
  //   the hook; then "q" is composed and the composition stopped. In the
  //   other a letter is typed, which takes the composition out through the
  //   hook.
  // Success criteria: The first view holds what the hook set ("fresh"); the
  //   next composition goes in at the caret ("qfresh") and leaves when it
  //   stops ("fresh"). The second view holds "fresh" with the typed letter
  //   at the caret ("mfresh").
  // Why it matters: set_text() ends the composition and frees its state;
  //   the view went on writing into that state after the hook returned.
  //
  // Given
  const FixedText fixed;
  Replacing changed({0, 0, 200, 100}, "changed", {0, 0, 200, 100});
  changed.set_text("ab");
  Replacing typed({0, 0, 200, 100}, "typed", {0, 0, 200, 100});
  typed.set_text("ab");
  Message composing = composition_without_end("xy");
  Message longer = composition_without_end("xyz");
  Message next = composition_without_end("q");
  Message stopped = composition_without_end("");

  // When
  changed.message_received(&composing);
  const std::string composed(changed.text());
  changed.replace_on_next_deletion();
  changed.message_received(&longer);
  const std::string replaced(changed.text());
  changed.message_received(&next);
  const std::string composed_again(changed.text());
  changed.message_received(&stopped);
  typed.message_received(&composing);
  typed.replace_on_next_deletion();
  typed.key_down("m");

  // Then
  EXPECT_EQ(composed, "xyab");
  EXPECT_EQ(replaced, "fresh");
  EXPECT_EQ(composed_again, "qfresh");
  EXPECT_EQ(changed.text(), "fresh");
  EXPECT_EQ(typed.text(), "mfresh");
}

}  // namespace
