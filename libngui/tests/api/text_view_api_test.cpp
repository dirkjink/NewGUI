/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The programming interface of TextView without a window: geometry, words,
// undo and redo, settings and the clipboard, as an application calls them.

#include "support/bytes.hpp"
#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/text_view.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

// The fixed text system (7 pixels a byte, lines of 14) while it lives.
class FixedText {
 public:
  FixedText() { text::TextSystem::set_default(&text_); }
  ~FixedText() { text::TextSystem::set_default(nullptr); }
  FixedText(const FixedText&) = delete;
  FixedText& operator=(const FixedText&) = delete;
  FixedText(FixedText&&) = delete;
  FixedText& operator=(FixedText&&) = delete;

 private:
  test::FixedTextSystem text_;
};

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

// The selection of \a view as a pair.
std::pair<std::int32_t, std::int32_t> selection(const widgets::TextView& view) {
  std::int32_t start = -1;
  std::int32_t end = -1;
  view.get_selection(&start, &end);
  return {start, end};
}

TEST(TextViewApiTest, LinesAnswerForTheirNumbersAndPoints) {
  // What is tested: "ab\ncdef\n" in a text view of 200 × 100 (text at
  //   (3, 1)): line_width() of each line and of numbers outside;
  //   line_at() of a point in the second line; offset_at() of a line before
  //   the first and after the last; go_to_line(1), then current_line().
  // Success criteria: The first line is 14 wide (two bytes), the second 28;
  //   lines that do not exist are 0 wide. The point 16 pixels down is in
  //   line 1. Line -1 begins at 0, a line past the end at the text's end.
  //   go_to_line(1) places the caret at its start (3) and current_line()
  //   answers 1.
  // Why it matters: Editors ask these to show line numbers and to jump to
  //   a line (Haiku's GoToLine(), CurrentLine()).
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("ab\ncdef\n");

  // When
  const float first = view.line_width(0);
  const float second = view.line_width(1);
  const float before = view.line_width(-1);
  const float after = view.line_width(view.count_lines());
  const std::int32_t at_point = view.line_at(gfx::Point{5, 1 + 14 + 2});
  const std::int32_t start_before = view.offset_at(-1);
  const std::int32_t start_after = view.offset_at(view.count_lines());
  view.go_to_line(1);

  // Then
  EXPECT_EQ(first, 14);
  EXPECT_EQ(second, 28);
  EXPECT_EQ(before, 0);
  EXPECT_EQ(after, 0);
  EXPECT_EQ(at_point, 1);
  EXPECT_EQ(start_before, 0);
  EXPECT_EQ(start_after, 8);
  EXPECT_EQ(selection(view), (std::pair{3, 3}));
  EXPECT_EQ(view.current_line(), 1);
}

TEST(TextViewApiTest, WordsFollowHaikusCharacterClasses) {
  // What is tested: find_word() in "ab==cd''ef,,gh((ij))kl" at a letter, an
  //   operator, a quote, a punctuation mark, an opening and a closing
  //   parenthesis; at -1 and past the end; with only one of the two
  //   results asked for; then the same text typed hidden (hide_typing()).
  // Success criteria: Each word is the run of characters of one class, as
  //   in Haiku: (0, 2) letters, (2, 4) "==", (6, 8) quotes, (10, 12) commas,
  //   (14, 16) "((", (18, 20) "))". Before the text both ends are 0, past
  //   it both are the length. Hidden text is one word.
  // Why it matters: A double click selects such a word; code and paths
  //   are selected in pieces as in Haiku's text views, a password as a
  //   whole (no hint of its characters).
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("ab==cd''ef,,gh((ij))kl");
  const auto word = [&view](std::int32_t offset) {
    std::int32_t from = -1;
    std::int32_t to = -1;
    view.find_word(offset, &from, &to);
    return std::pair{from, to};
  };

  // When
  const auto letters = word(1);
  const auto operators = word(2);
  const auto quotes = word(6);
  const auto commas = word(10);
  const auto opening = word(14);
  const auto closing = word(18);
  const auto before = word(-1);
  const auto past = word(100);
  std::int32_t only_end = -1;
  view.find_word(0, nullptr, &only_end);
  std::int32_t only_start = -1;
  view.find_word(3, &only_start, nullptr);
  view.find_word(-1, nullptr, nullptr);
  view.find_word(100, nullptr, nullptr);
  view.hide_typing(true);
  view.set_text("ab==cd");
  const auto hidden = word(2);

  // Then
  EXPECT_EQ(letters, (std::pair{0, 2}));
  EXPECT_EQ(operators, (std::pair{2, 4}));
  EXPECT_EQ(quotes, (std::pair{6, 8}));
  EXPECT_EQ(commas, (std::pair{10, 12}));
  EXPECT_EQ(opening, (std::pair{14, 16}));
  EXPECT_EQ(closing, (std::pair{18, 20}));
  EXPECT_EQ(before, (std::pair{0, 0}));
  EXPECT_EQ(past, (std::pair{22, 22}));
  EXPECT_EQ(only_end, 2);
  EXPECT_EQ(only_start, 2);
  EXPECT_EQ(hidden, (std::pair{0, 6}));
}

TEST(TextViewApiTest, CutAndClearAreUndoneAndRedone) {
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

TEST(TextViewApiTest, ANewTextForgetsTheRecordedStep) {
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

TEST(TextViewApiTest, WithoutUndoNothingIsRecorded) {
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

TEST(TextViewApiTest, OnlyAnEditableViewTakesTheClipboard) {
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

TEST(TextViewApiTest, AReadOnlyViewMovesItsCaretOrScrolls) {
  // What is tested: A read-only text view of 100 × 50 with 20 lines
  //   ("line 0 is long enough" ...), not wrapping: Right, End and a letter
  //   typed; then also not selectable: Down, Up, Page Down, Page Up, End, Home,
  //   Right and Left, each followed by the scrolled bounds.
  // Success criteria: Selectable, the arrows move the caret (Right to 1,
  //   End to the line's end, 21) and the letter is not inserted. Not
  //   selectable, the keys scroll as in Haiku: Down by 12 pixels, Up back,
  //   Page Down by a page (the line the view's bottom cuts, the fourth at
  //   43, comes to the top below the inset of 1: 42), Page Up back, End to the
  //   text's bottom (20 lines and the empty one after the last line break, of
  //   14 each, the insets of 1, minus the view's 50: 246), Home to the top,
  //   Right by 10, Left back.
  // Why it matters: Read-only text views (a log, a help text) are read
  //   with the keyboard.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 100, 50}, "view", {0, 0, 100, 50});
  std::string lines;
  for (int i = 0; i < 20; i++) {
    lines += "line " + std::to_string(i) + " is long enough\n";
  }
  view.set_word_wrap(false);
  view.set_text(lines);
  view.make_editable(false);
  const auto press = [&view](char key) {
    view.key_down(std::string(1, key));
    return view.bounds();
  };

  // When
  (void)press(keys::right_arrow);
  const auto right = selection(view);
  (void)press(keys::end);
  const auto end = selection(view);
  (void)press('x');
  const std::string typed(view.text());
  view.make_selectable(false);
  const gfx::Rect down = press(keys::down_arrow);
  const gfx::Rect up = press(keys::up_arrow);
  const gfx::Rect page_down = press(keys::page_down);
  const gfx::Rect page_up = press(keys::page_up);
  const gfx::Rect bottom = press(keys::end);
  const gfx::Rect top = press(keys::home);
  const gfx::Rect scrolled_right = press(keys::right_arrow);
  const gfx::Rect scrolled_left = press(keys::left_arrow);

  // Then
  EXPECT_EQ(right, (std::pair{1, 1}));
  EXPECT_EQ(end, (std::pair{21, 21}));
  EXPECT_EQ(typed, lines);
  EXPECT_EQ(down.y0, 12);
  EXPECT_EQ(up.y0, 0);
  EXPECT_EQ(page_down.y0, 42);
  EXPECT_EQ(page_up.y0, 0);
  EXPECT_EQ(bottom.y0, 246);
  EXPECT_EQ(top.y0, 0);
  EXPECT_EQ(scrolled_right.x0, 10);
  EXPECT_EQ(scrolled_left.x0, 0);
}

TEST(TextViewApiTest, SettingsReportWhatWasSet) {
  // What is tested: The getters of a new text view and after setting:
  //   tab_width() after set_tab_width(40) (twice), alignment() after
  //   set_alignment(center) (twice), does_autoindent() after
  //   set_autoindent(true), text_color() after set_text_color(red),
  //   is_resizable() after make_resizable(true); select(4, 2) and
  //   set_insets() with the insets it has; get_font_and_color() of the
  //   selection with a color asked for.
  // Success criteria: Each getter answers what was set; setting the same
  //   value again changes nothing. A reversed selection is ignored (the
  //   caret stays at 0). Insets set to what they are leave the text rect.
  //   The selection's color is the text color set.
  // Why it matters: Applications read the settings back to save them or to
  //   show them in their menus.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("abcdef");
  const float default_tab = view.tab_width();
  const layout::HorizontalAlignment default_alignment = view.alignment();
  const bool default_indent = view.does_autoindent();
  const bool default_resizable = view.is_resizable();
  const gfx::Rect text_rect = view.text_rect();
  float left = 0;
  float top = 0;
  float right = 0;
  float bottom = 0;
  left = view.insets().left;
  top = view.insets().top;
  right = view.insets().right;
  bottom = view.insets().bottom;

  // When
  view.set_tab_width(40);
  view.set_tab_width(40);
  view.set_alignment(layout::HorizontalAlignment::center);
  view.set_alignment(layout::HorizontalAlignment::center);
  view.set_autoindent(true);
  view.set_text_color(gfx::Color{1, 0, 0, 1});
  view.select(4, 2);
  const auto reversed = selection(view);
  view.set_insets(left, top, right, bottom);
  const gfx::Rect same_insets = view.text_rect();
  view.select(0, 6);
  gfx::Color color{0, 0, 0, 0};
  bool same_color = false;
  view.get_font_and_color(nullptr, nullptr, &color, &same_color);
  view.make_resizable(true);

  // Then
  EXPECT_GT(default_tab, 0);
  EXPECT_EQ(default_alignment, layout::HorizontalAlignment::left);
  EXPECT_FALSE(default_indent);
  EXPECT_FALSE(default_resizable);
  EXPECT_EQ(view.tab_width(), 40);
  EXPECT_EQ(view.alignment(), layout::HorizontalAlignment::center);
  EXPECT_TRUE(view.does_autoindent());
  EXPECT_EQ(view.text_color(), (gfx::Color{1, 0, 0, 1}));
  EXPECT_EQ(reversed, (std::pair{0, 0}));
  EXPECT_EQ(same_insets, text_rect);
  EXPECT_EQ(color, (gfx::Color{1, 0, 0, 1}));
  EXPECT_TRUE(same_color);
  EXPECT_TRUE(view.is_resizable());
}

TEST(TextViewApiTest, ThePreferredSizeIsAtLeastTheMinimum) {
  // What is tested: get_preferred_size() of a text view of 30 × 10 (smaller
  //   than its minimum) and of one of 200 × 100; resize_to_preferred() of
  //   the small one; only the width or the height asked for.
  // Success criteria: The minimum is three lines' heights wide plus the
  //   insets (3 * 14 + 6 = 48) and one line high plus the insets (14 + 2 =
  //   16): the small view prefers that, the large one its size.
  //   resize_to_preferred() resizes the small view to 48 × 16.
  // Why it matters: Without a layout, Haiku's code sizes its text views
  //   with ResizeToPreferred().
  //
  // Given
  const FixedText fixed;
  widgets::TextView small({0, 0, 30, 10}, "small", {0, 0, 30, 10});
  widgets::TextView large({0, 0, 200, 100}, "large", {0, 0, 200, 100});
  small.set_text("abc");
  large.set_text("abc");

  // When
  float small_width = 0;
  float small_height = 0;
  small.get_preferred_size(&small_width, &small_height);
  float large_width = 0;
  float large_height = 0;
  large.get_preferred_size(&large_width, nullptr);
  large.get_preferred_size(nullptr, &large_height);
  small.resize_to_preferred();

  // Then
  EXPECT_EQ(small_width, 48);
  EXPECT_EQ(small_height, 16);
  EXPECT_EQ(large_width, 200);
  EXPECT_EQ(large_height, 100);
  EXPECT_EQ(small.bounds().width(), 48);
  EXPECT_EQ(small.bounds().height(), 16);
}

// A FixedTextSystem that also has a family whose name fills the 64 bytes of
// a flattened run's name field.
class LongFamilyTextSystem : public test::FixedTextSystem {
 public:
  static inline const std::string family = std::string(64, 'F');

  [[nodiscard]] std::vector<text::FontFamilyStyle> styles() const override {
    std::vector<text::FontFamilyStyle> all = FixedTextSystem::styles();
    all.push_back({.family = family,
                   .style = "Regular",
                   .font = 2,
                   .face = text::FontFace::regular});
    return all;
  }
};

TEST(TextViewApiTest, ARunArrayIsReadBackWithoutOverrunningItsFields) {
  // What is tested: unflatten_run_array() of a flattened run whose family
  //   name fills its field of 64 bytes without a terminating 0, followed by
  //   a style field of "Bold", with a text system that has a family of that
  //   name; and set_run_array() with no runs on a view that is not
  //   stylable.
  // Success criteria: The run is read (offset and color as written); the
  //   name stops at the field's end, so the run's family is the name of 64
  //   bytes (read on into "Bold" it would name no family and be refused).
  //   The empty run array leaves the view's style as it was.
  // Why it matters: Run arrays come from the clipboard and from drops of
  //   other applications; a name without its 0 must not read the next
  //   field as part of it.
  //
  // Given
  LongFamilyTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::TextRun run;
  run.offset = 3;
  run.color = gfx::Color::from_rgba8(10, 20, 30, 255);
  std::vector<std::byte> flat = widgets::TextView::flatten_run_array({run});
  // header 12 bytes, offset 4: the family field from 16 to 80
  for (std::size_t i = 16; i < 80; i++) {
    flat[i] = static_cast<std::byte>('F');
  }
  // the style field from 80 to 144
  for (std::size_t i = 0; const char c : std::string_view("Bold")) {
    flat[80 + i++] = static_cast<std::byte>(c);
  }
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("abc");
  view.set_stylable(false);
  text::Font before;
  view.get_font_and_color(0, &before, nullptr);

  // When
  const auto runs = widgets::TextView::unflatten_run_array(flat);
  view.set_run_array(0, 3, {});
  text::Font after;
  view.get_font_and_color(0, &after, nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(runs.has_value());
  ASSERT_EQ(runs->size(), 1U);
  EXPECT_EQ(runs->front().offset, 3);
  EXPECT_EQ(runs->front().color, gfx::Color::from_rgba8(10, 20, 30, 255));
  EXPECT_EQ(runs->front().font.family(), LongFamilyTextSystem::family);
  EXPECT_EQ(after, before);
}

TEST(TextViewApiTest, KeysOutsideTheTextChangeNothing) {
  // What is tested: key_down() of a text view without a window (no
  //   modifiers): no bytes; Escape, Insert and a function key; a disallowed
  //   character; Backspace at the start and Delete at the end; an arrow in
  //   an empty view.
  // Success criteria: None of them changes the text ("ab") or moves the
  //   caret; in the empty view the arrow leaves the caret at 0.
  // Why it matters: Keys a text view does not use go on to its parents
  //   (Escape closes dialogs); keys at the ends of the text must not
  //   delete what is not there.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  widgets::TextView empty({0, 0, 200, 100}, "empty", {0, 0, 200, 100});
  view.set_text("ab");
  view.disallow_char('x');
  view.disallow_char('x');

  // When
  view.key_down("");
  view.key_down(std::string(1, keys::escape));
  view.key_down(std::string(1, keys::insert));
  view.key_down(std::string(1, keys::function_key));
  view.key_down("x");
  view.key_down(std::string(1, keys::backspace));
  const auto after_backspace = selection(view);
  view.select(2, 2);
  view.key_down(std::string(1, keys::del));
  empty.key_down(std::string(1, keys::left_arrow));

  // Then
  EXPECT_EQ(view.text(), "ab");
  EXPECT_EQ(after_backspace, (std::pair{0, 0}));
  EXPECT_EQ(selection(view), (std::pair{2, 2}));
  EXPECT_EQ(selection(empty), (std::pair{0, 0}));
}

TEST(TextViewApiTest, TheTextRectAndInsetsAreKeptAsGiven) {
  // What is tested: set_text_rect() with the rect it has; with one that
  //   reaches beyond the bounds at the top left; set_insets(), then
  //   set_text_rect() again; set_insets() changing only the bottom;
  //   set_text_rect() of a view that does not wrap.
  // Success criteria: The same rect changes nothing. A rect beyond the
  //   bounds gives insets of 0 there (no text hidden). Insets set
  //   explicitly stay when the text rect changes. A view that does not
  //   wrap keeps its text rect as wide as its text.
  // Why it matters: Haiku's code places the text with SetTextRect() and
  //   SetInsets(); what it set must hold.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {10, 10, 190, 90});
  view.set_text("abc");
  const gfx::Rect given = view.text_rect();

  // When
  view.set_text_rect({10, 10, 190, 90});
  const gfx::Rect same = view.text_rect();
  view.set_text_rect({-5, -5, 190, 90});
  const float left = view.insets().left;
  const float top = view.insets().top;
  view.set_insets(4, 4, 4, 4);
  view.set_insets(4, 4, 4, 6);
  view.set_text_rect({20, 20, 180, 80});
  const float right = view.insets().right;
  const float bottom = view.insets().bottom;
  const gfx::Rect inset = view.text_rect();
  view.set_word_wrap(false);
  view.set_text_rect({30, 30, 100, 60});
  const gfx::Rect unwrapped = view.text_rect();

  // Then
  EXPECT_EQ(same, given);
  EXPECT_EQ(left, 0);
  EXPECT_EQ(top, 0);
  EXPECT_EQ(right, 4);
  EXPECT_EQ(bottom, 6);
  EXPECT_EQ(inset.x0, 4);
  EXPECT_EQ(inset.x1, 196);
  EXPECT_EQ(unwrapped.x0, 4);
  EXPECT_EQ(unwrapped.width(), 21);
}

TEST(TextViewApiTest, SmallSettersIgnoreWhatChangesNothing) {
  // What is tested: set_max_bytes(2) on "aé" (é is two bytes);
  //   set_alignment() with use_full_width; hide_typing(false) on a view
  //   that does not hide; make_selectable(true) on a selectable one;
  //   insert(1, ""); highlight() of an empty range; scroll_to_selection()
  //   of a view whose selection is in sight; can_end_line(-1);
  //   get_text_region() into nullptr; get_selection() of a view that
  //   cannot select; get_height_for_width() of an editable view.
  // Success criteria: The text is cut before the character that does not
  //   fit whole ("a"); the alignment stays left (only left, right and
  //   center are taken); the rest changes nothing: the text, the
  //   selection, the bounds. A view that cannot select reports (0, 0). An
  //   editable view's height for a width is the view's default (no
  //   height of its text).
  // Why it matters: A maximum length must not leave half a character;
  //   settings that change nothing must not disturb the text.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("a\xc3\xa9");

  // When
  view.set_max_bytes(2);
  const std::string cut(view.text());
  view.set_alignment(layout::HorizontalAlignment::use_full_width);
  view.hide_typing(false);
  view.make_selectable(true);
  const auto before_insert = selection(view);
  view.insert(1, "");
  const auto after_insert = selection(view);
  view.select(1, 1);
  view.highlight(1, 1);
  view.scroll_to_selection();
  const auto after_scroll = selection(view);
  const bool before_text = view.can_end_line(-1);
  view.get_text_region(0, 1, nullptr);
  view.select(0, 1);
  view.make_selectable(false);
  const auto unselectable = selection(view);
  float min = -1;
  float max = -1;
  float preferred = -1;
  view.get_height_for_width(100, &min, &max, &preferred);

  // Then
  EXPECT_EQ(cut, "a");
  EXPECT_EQ(view.alignment(), layout::HorizontalAlignment::left);
  EXPECT_FALSE(view.is_typing_hidden());
  EXPECT_EQ(view.text(), "a");
  EXPECT_EQ(view.bounds(), (gfx::Rect{0, 0, 200, 100}));
  EXPECT_EQ(after_insert, before_insert);
  EXPECT_EQ(after_scroll, (std::pair{1, 1}));
  EXPECT_FALSE(before_text);
  EXPECT_EQ(unselectable, (std::pair{0, 0}));
  EXPECT_FALSE(view.has_height_for_width());
}

TEST(TextViewApiTest, AssistiveTechnologyIsToldWhatItCannotDo) {
  // What is tested: perform_accessible_action() on text views: set_value
  //   without "value"; set_value "" on an empty view; click (not a text
  //   action); set_text_selection with an item before the first, after
  //   the last and a negative character; replace_selected_text in a view
  //   that can edit but not select; set_text_selection there;
  //   get_accessible_info() of a view hiding its typing, of a label with an
  //   accessible name, and into nullptr.
  // Success criteria: A missing value is an invalid argument; an empty
  //   value for an empty text succeeds and changes nothing; click is the
  //   view's default (not supported); places outside the text are invalid
  //   arguments. A view that cannot select replaces at its caret ("aXb"
  //   with the caret at 1) and refuses a selection (not supported). Hidden
  //   typing is a password input without a value; a label keeps its
  //   accessible name.
  // Why it matters: Screen readers act on text fields; they must hear why
  //   an action fails, and must not read a password.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  const Message no_value;
  Message empty_value;
  (void)empty_value.add_string("value", "");
  Message x_value;
  (void)x_value.add_string("value", "X");
  const auto selecting = [](std::int32_t item, std::int32_t character) {
    Message data;
    (void)data.add_int32("anchorItem", item);
    (void)data.add_int32("anchorCharacter", character);
    (void)data.add_int32("focusItem", 0);
    (void)data.add_int32("focusCharacter", 0);
    return data;
  };
  using accessibility::AccessibleAction;

  // When
  const auto missing =
      view.perform_accessible_action(AccessibleAction::set_value, no_value);
  const auto empty =
      view.perform_accessible_action(AccessibleAction::set_value, empty_value);
  const auto click =
      view.perform_accessible_action(AccessibleAction::click, no_value);
  view.set_text("ab");
  const auto before_first = view.perform_accessible_action(
      AccessibleAction::set_text_selection, selecting(-1, 0));
  const auto after_last = view.perform_accessible_action(
      AccessibleAction::set_text_selection, selecting(5, 0));
  const auto negative = view.perform_accessible_action(
      AccessibleAction::set_text_selection, selecting(0, -1));
  view.select(1, 1);
  view.make_selectable(false);
  const auto replaced = view.perform_accessible_action(
      AccessibleAction::replace_selected_text, x_value);
  const std::string replaced_text(view.text());
  const auto refused = view.perform_accessible_action(
      AccessibleAction::set_text_selection, selecting(0, 0));
  widgets::TextView password({0, 0, 200, 100}, "password", {0, 0, 200, 100});
  password.hide_typing(true);
  password.set_text("secret");
  accessibility::AccessibleInfo hidden;
  password.get_accessible_info(&hidden);
  password.get_accessible_info(nullptr);
  widgets::TextView label({0, 0, 200, 100}, "label", {0, 0, 200, 100});
  label.make_editable(false);
  label.make_selectable(false);
  label.set_text("Name");
  label.set_accessible_name("Your name");
  accessibility::AccessibleInfo label_info;
  label.get_accessible_info(&label_info);

  // Then
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(empty.has_value());
  ASSERT_FALSE(click.has_value());
  EXPECT_EQ(click.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(before_first.has_value());
  EXPECT_EQ(before_first.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(after_last.has_value());
  EXPECT_EQ(after_last.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(negative.has_value());
  EXPECT_EQ(negative.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(replaced.has_value());
  EXPECT_EQ(replaced_text, "aXb");
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::not_supported);
  EXPECT_EQ(hidden.role, accessibility::AccessibleRole::password_input);
  EXPECT_EQ(hidden.value, "");
  EXPECT_EQ(label_info.role, accessibility::AccessibleRole::label);
  EXPECT_EQ(label_info.name, "Your name");
}

// The fixed text system with a grapheme of Unicode: a combining acute accent
// (U+0301) belongs to the character before it.
class CombiningText : public test::FixedTextSystem {
 public:
  [[nodiscard]] std::vector<text::TextBoundaryFlags> boundaries(
      std::string_view text) const override {
    std::vector<text::TextBoundaryFlags> flags =
        FixedTextSystem::boundaries(text);
    for (std::size_t i = 0; i + 1 < text.size(); i++) {
      if (text.substr(i, 2) == "\xCC\x81") {
        flags[i] = text::TextBoundaryFlags{};
      }
    }
    return flags;
  }
};

TEST(TextViewApiTest, ACharacterOfManyBytesIsReportedInPieces) {
  // What is tested: With a text system that keeps a combining accent with
  //   the character before it: "e" followed by 200 combining acute accents
  //   (U+0301, two bytes each) and "z" in a text view that does not wrap,
  //   which is one grapheme of 401 bytes and one of 1. Its text runs for
  //   assistive technology, and the byte offsets of the run's characters.
  // Success criteria: One run whose value is the whole text and whose
  //   character lengths add up to the value's bytes: the long grapheme is
  //   given as pieces of at most 255 bytes that end between code points
  //   (255 and 146), then the "z" (1), with a position and a width each.
  //   The characters begin at the bytes 0, 255 and 401; the place after the
  //   last is byte 402.
  // Why it matters: A character's length is one byte wide. The long
  //   grapheme was reported with 255 bytes while the value carried all 401,
  //   so a screen reader looked up every character after it at the wrong
  //   bytes of the value.
  //
  // Given
  CombiningText combining;
  text::TextSystem::set_default(&combining);
  std::string text = "e";
  for (int i = 0; i < 200; i++) {
    text += "\xCC\x81";
  }
  text += "z";
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_word_wrap(false);
  view.set_text(text);

  // When
  std::vector<accessibility::AccessibleItem> runs;
  view.get_accessible_text(&runs, nullptr);
  std::vector<std::int32_t> offsets;
  for (std::int32_t character = 0; character <= 3; character++) {
    offsets.push_back(
        view.accessible_text_offset({.item = 0, .character = character}));
  }
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_EQ(runs.size(), 1U);
  EXPECT_EQ(runs[0].info.value, text);
  EXPECT_EQ(runs[0].info.character_lengths,
            (std::vector<std::uint8_t>{255, 146, 1}));
  EXPECT_EQ(runs[0].info.character_positions.size(), 3U);
  EXPECT_EQ(runs[0].info.character_widths.size(), 3U);
  EXPECT_EQ(offsets, (std::vector<std::int32_t>{0, 255, 401, 402}));
}

TEST(TextViewApiTest, AViewMadeForALayoutTakesItsFontAndColor) {
  // What is tested: The layout constructor with an initial font (the bold
  //   role font) and color (blue); "abc" set; get_font_and_color() of it.
  // Success criteria: The text has the font and the color given.
  // Why it matters: Haiku's code makes text views for layouts with their
  //   own font and color (BTextView(name, font, color, flags)).
  //
  // Given
  const FixedText fixed;
  const text::Font bold = text::Font::bold();
  const gfx::Color blue{0, 0, 1, 1};
  widgets::TextView view("view", &bold, &blue, ViewFlags{});

  // When
  view.set_text("abc");
  text::Font font;
  gfx::Color color{0, 0, 0, 0};
  view.get_font_and_color(1, &font, &color);

  // Then
  EXPECT_EQ(font, bold);
  EXPECT_EQ(color, blue);
}

TEST(TextViewApiTest, UndoWithNothingToUndoChangesNothing) {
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

TEST(TextViewApiTest, UndoRightAfterItIsSwitchedOnChangesNothing) {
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

TEST(TextViewApiTest, AKeyAfterAnUndoneStepBeginsAStepOfItsOwn) {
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

TEST(TextViewApiTest, UndoRestoresATextLongerThanTheLimit) {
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

TEST(TextViewApiTest, UndoTakesTheIndentOfANewLineOutToo) {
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

TEST(TextViewApiTest, StyledCutAndPasteAreRedoneWithTheirStyles) {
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

TEST(TextViewApiTest, EndStopsBeforeTheLastLineBreak) {
  // What is tested: In "ab\n" (an empty line after the line break) with
  //   the caret at 0: End; then Down and End on the empty line.
  // Success criteria: End goes to the end of "ab" (2), before the line
  //   break, not after it; on the empty last line End stays at 3.
  // Why it matters: End must not jump to the next line (Haiku's
  //   _HandlePageKey()).
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("ab\n");

  // When
  view.key_down(std::string(1, keys::end));
  const auto end = selection(view);
  view.key_down(std::string(1, keys::down_arrow));
  view.key_down(std::string(1, keys::end));
  const auto last = selection(view);

  // Then
  EXPECT_EQ(end, (std::pair{2, 2}));
  EXPECT_EQ(last, (std::pair{3, 3}));
}

TEST(TextViewApiTest, AReadOnlyViewOnADarkBackgroundIsLightened) {
  // What is tested: A text view of 200 × 100 under a palette whose
  //   document background is dark gray (26 of 255): made read-only, then
  //   editable again; its text rectangle and insets set to what they are.
  // Success criteria: Read-only, its background is not the document
  //   background (Haiku tints a dark one lighter, 0.853, as darkening it
  //   would not show); editable again, it is the document background.
  //   Setting the same text rectangle and insets changes nothing.
  // Why it matters: A read-only field must look different in dark color
  //   schemes too.
  //
  // Given
  const FixedText fixed;
  look::Palette dark = look::Palette::light();
  const gfx::Color background = gfx::Color::from_rgba8(26, 26, 26);
  dark.set(look::ColorRole::document_background, background);
  look::Palette::set_current(dark);
  widgets::TextView view({0, 0, 200, 100}, "text", {0, 0, 200, 100});
  view.set_text("abc");
  const gfx::Rect rect = view.text_rect();

  // When
  view.make_editable(false);
  const gfx::Color read_only = view.view_color().value_or(background);
  view.make_editable(true);
  const gfx::Color editable = view.view_color().value_or(gfx::Color{});
  view.set_text_rect(rect);
  float left = -1;
  float top = -1;
  float right = -1;
  float bottom = -1;
  left = view.insets().left;
  top = view.insets().top;
  right = view.insets().right;
  bottom = view.insets().bottom;
  view.set_insets(left, top, right, bottom);
  look::Palette::set_current(look::Palette::light());

  // Then
  EXPECT_NE(read_only, background);
  EXPECT_EQ(editable, background);
  EXPECT_EQ(view.text_rect(), rect);
}

TEST(TextViewApiTest, AReadOnlyViewOnALightRedBackgroundIsDarkened) {
  // What is tested: A text view under a palette whose document background is
  //   pure red (255, 0, 0), made read-only.
  // Success criteria: Its background is darker than the document background:
  //   its red is below 255.
  // Why it matters: Haiku's _UneditableTint() darkens a background that
  //   rgb_color::IsLight() calls light, by the perceived brightness (139 for
  //   pure red); a plain weighted sum (76) called it dark and lightened it,
  //   which leaves the red at 255.
  //
  // Given
  const FixedText fixed;
  look::Palette red = look::Palette::light();
  const gfx::Color background = gfx::Color::from_rgba8(255, 0, 0);
  red.set(look::ColorRole::document_background, background);
  look::Palette::set_current(red);
  widgets::TextView view({0, 0, 200, 100}, "text", {0, 0, 200, 100});
  view.set_text("abc");

  // When
  view.make_editable(false);
  const gfx::Color read_only = view.view_color().value_or(background);
  look::Palette::set_current(look::Palette::light());

  // Then
  EXPECT_LT(read_only.r, background.r);
}

TEST(TextViewApiTest, QueriesOutsideTheTextAnswerNothing) {
  // What is tested: A text view "abc": get_text() before the text, of no
  //   length, after it and of 2 bytes from 1; byte_at() before and after
  //   the text; can_end_line() outside it; get_selection() into one
  //   pointer only; set_does_undo() twice on and twice off; set_alignment()
  //   to what it is and to a value that is no alignment of text (unset);
  //   an empty text inserted.
  // Success criteria: Outside the text get_text() is empty and byte_at()
  //   0, no line ends there; "bc" is read. The one pointer gets its end of
  //   the selection (1 to 2). Undo stays as set; the alignment stays left;
  //   the empty text changes nothing (still "abc", selection 1 to 2).
  // Why it matters: Ported code calls these with any offset and argument,
  //   as Haiku's BTextView allows.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "text", {0, 0, 200, 100});
  view.set_text("abc");
  view.select(1, 2);

  // When
  const std::string before = view.get_text(-1, 2);
  const std::string none = view.get_text(0, 0);
  const std::string after = view.get_text(3, 1);
  const std::string inside = view.get_text(1, 2);
  const std::uint8_t byte_before = view.byte_at(-1);
  const std::uint8_t byte_after = view.byte_at(3);
  const bool line_before = view.can_end_line(-1);
  const bool line_after = view.can_end_line(4);
  std::int32_t start = -1;
  std::int32_t end = -1;
  view.get_selection(&start, nullptr);
  view.get_selection(nullptr, &end);
  view.set_does_undo(true);
  view.set_does_undo(true);
  const bool undo_on = view.does_undo();
  view.set_does_undo(false);
  view.set_does_undo(false);
  const bool undo_off = !view.does_undo();
  view.set_alignment(layout::HorizontalAlignment::left);
  view.set_alignment(layout::HorizontalAlignment::unset);
  view.insert("");

  // Then
  EXPECT_EQ(before, "");
  EXPECT_EQ(none, "");
  EXPECT_EQ(after, "");
  EXPECT_EQ(inside, "bc");
  EXPECT_EQ(byte_before, 0);
  EXPECT_EQ(byte_after, 0);
  EXPECT_FALSE(line_before);
  EXPECT_FALSE(line_after);
  EXPECT_EQ(start, 1);
  EXPECT_EQ(end, 2);
  EXPECT_TRUE(undo_on);
  EXPECT_TRUE(undo_off);
  EXPECT_EQ(view.alignment(), layout::HorizontalAlignment::left);
  EXPECT_EQ(view.text(), "abc");
  EXPECT_EQ(selection(view), std::pair(1, 2));
}

TEST(TextViewApiTest, RunsThatStyleNothingAreSkipped) {
  // What is tested: A stylable text view: "abc" inserted with an empty run
  //   array; "de" inserted at the end with runs bold at 0, plain at 0 and
  //   bold at 5 (beyond the 2 inserted bytes).
  // Success criteria: The empty array leaves the plain font. Of the second
  //   array only the plain run styles text: the bold run at 0 ends where it
  //   begins, the one at 5 begins after the inserted text. All of "abcde"
  //   is in one plain run.
  // Why it matters: Run arrays come from drops and callers with any
  //   offsets (Haiku's text_run_array); a run must not style text outside
  //   its range.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "text", {0, 0, 200, 100});
  view.set_stylable(true);
  const widgets::TextRunArray none;
  const gfx::Color black{0, 0, 0, 1};
  const widgets::TextRunArray runs = {
      {.offset = 0, .font = text::Font::bold(), .color = black},
      {.offset = 0, .font = text::Font::plain(), .color = black},
      {.offset = 5, .font = text::Font::bold(), .color = black}};

  // When
  view.insert("abc", &none);
  view.insert(3, "de", &runs);
  const widgets::TextRunArray result = view.run_array(0, 5);

  // Then
  EXPECT_EQ(view.text(), "abcde");
  ASSERT_EQ(result.size(), 1U);
  EXPECT_EQ(result[0].font, text::Font::plain());
}

// A text view whose delete_text() hook can be called.
class Deleting : public widgets::TextView {
 public:
  using TextView::delete_text;
  using TextView::TextView;
};

TEST(TextViewApiTest, ErasingAroundTheSelectionKeepsWhatIsLeftOfIt) {
  // What is tested: "abcdefgh" with 2 to 5 selected: 3 to 6 deleted
  //   (delete_text()); with 2 to 5 selected again (of "abcdefgh"), 3 to 4
  //   deleted. Then insets
  //   changed one side at a time; the text color set and set back to the
  //   text role twice; made read-only while it has a text color of its
  //   own; a layout of its own laid out; the height of a line it does not
  //   have.
  // Success criteria: A selection ending inside the erased range ends
  //   where it began (2 to 3); one around it shrinks by its length (2 to
  //   4). Each changed inset is kept. With a color of its own the view
  //   keeps it when made read-only (it does not use the system colors).
  //   The layout leaves the text as it is. A line it does not have is as
  //   high as the null style's (the font's height, more than 0).
  // Why it matters: The selection must stay on the text the user chose
  //   (Haiku's DeleteText()); colors a program chose are not replaced.
  //
  // Given
  const FixedText fixed;
  Deleting view({0, 0, 200, 100}, "text", {0, 0, 200, 100});
  view.set_text("abcdefgh");
  const gfx::Color red{1, 0, 0, 1};

  // When
  view.select(2, 5);
  view.delete_text(3, 6);
  const auto ends_inside = selection(view);
  view.set_text("abcdefgh");
  view.select(2, 5);
  view.delete_text(3, 4);
  const auto around = selection(view);
  view.set_insets(1, 1, 1, 1);
  view.set_insets(1, 1, 2, 1);
  view.set_insets(1, 1, 2, 3);
  view.set_insets(1, 4, 2, 3);
  float left = 0;
  float top = 0;
  float right = 0;
  float bottom = 0;
  left = view.insets().left;
  top = view.insets().top;
  right = view.insets().right;
  bottom = view.insets().bottom;
  view.set_text_color(red);
  view.set_text_color(look::ColorRole::document_text);
  view.set_text_color(look::ColorRole::document_text);
  view.set_text_color(red);
  view.make_editable(false);
  const std::optional<gfx::Color> kept = view.text_color();
  (void)view.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::horizontal));
  view.layout(true);
  const float missing_line = view.line_height(99);

  // Then
  EXPECT_EQ(ends_inside, std::pair(2, 3));
  EXPECT_EQ(around, std::pair(2, 4));
  EXPECT_EQ(left, 1);
  EXPECT_EQ(top, 4);
  EXPECT_EQ(right, 2);
  EXPECT_EQ(bottom, 3);
  EXPECT_EQ(kept, std::optional<gfx::Color>(red));
  EXPECT_EQ(view.text(), "abcefgh");
  EXPECT_GT(missing_line, 0);
}

TEST(TextViewApiTest, AViewThatCannotBeUsedHasNoPaddingAndTinyViewsGrow) {
  // What is tested: A text view (200 by 100) made neither editable nor
  //   selectable, then given its bounds as text rect; a text view 2 by 2
  //   without the layout flag asked for its preferred size.
  // Success criteria: The first gets no insets (0 on every side: the
  //   padding is for the caret and the selection). The tiny view prefers
  //   more than its frame: at least its minimum size.
  // Why it matters: Labels made of text views sit flush (Haiku's
  //   _UpdateInsets()); a view too small for one line asks for room.
  //
  // Given
  const FixedText fixed;
  widgets::TextView view({0, 0, 200, 100}, "text", {0, 0, 200, 100});
  view.make_editable(false);
  view.make_selectable(false);
  widgets::TextView tiny({0, 0, 2, 2}, "tiny", {0, 0, 2, 2});

  // When
  view.set_text_rect(view.bounds());
  float left = -1;
  float top = -1;
  float right = -1;
  float bottom = -1;
  left = view.insets().left;
  top = view.insets().top;
  right = view.insets().right;
  bottom = view.insets().bottom;
  float width = 0;
  float height = 0;
  tiny.get_preferred_size(&width, &height);
  const gfx::Size min = tiny.min_size();

  // Then
  EXPECT_EQ(left, 0);
  EXPECT_EQ(top, 0);
  EXPECT_EQ(right, 0);
  EXPECT_EQ(bottom, 0);
  EXPECT_GT(width, 2);
  EXPECT_GT(height, 2);
  EXPECT_GE(width, min.w);
  EXPECT_GE(height, min.h);
}

TEST(TextViewApiTest, ASelectionBeforeTheErasedRangeStays) {
  // What is tested: In "abcdefghijklmnopqrstuvwxyz", 10 to 20 deleted
  //   (delete_text()) with the caret at 4; with 2 to 5 selected; with 2 to
  //   10 selected, which ends where the range begins.
  // Success criteria: Each selection is what it was: (4, 4), (2, 5) and
  //   (2, 10).
  // Why it matters: The hook promises that the selection follows; a caret
  //   before the deleted text became a selection up to it (4 to 10), as in
  //   Haiku's DeleteText(), for a subclass that deletes text elsewhere.
  //
  // Given
  const FixedText fixed;
  const std::string_view letters = "abcdefghijklmnopqrstuvwxyz";
  Deleting view({0, 0, 200, 100}, "text", {0, 0, 200, 100});
  const auto deleted_with = [&view, letters](std::int32_t start,
                                             std::int32_t end) {
    view.set_text(letters);
    view.select(start, end);
    view.delete_text(10, 20);
    return selection(view);
  };

  // When
  const auto caret = deleted_with(4, 4);
  const auto before = deleted_with(2, 5);
  const auto touching = deleted_with(2, 10);

  // Then
  EXPECT_EQ(caret, std::pair(4, 4));
  EXPECT_EQ(before, std::pair(2, 5));
  EXPECT_EQ(touching, std::pair(2, 10));
  EXPECT_EQ(view.text(), "abcdefghijuvwxyz");
}

TEST(TextViewApiTest, ACutIsRedoneOnlyWithAClipboard) {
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

TEST(TextViewApiTest, CopyAndCutWithoutASelectionChangeNothing) {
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

TEST(TextViewApiTest, ACutThatCannotReachTheClipboardKeepsTheText) {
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

TEST(TextViewApiTest, AHookMayReplaceTheTextWhileAStepIsUndone) {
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

// An input method's message with the text it composes, or the one that
// stops the composition for no text.
Message composition(std::string_view text) {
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

TEST(TextViewApiTest, AHookMayReplaceTheTextWhileAnInputMethodComposes) {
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
  Message composing = composition("xy");
  Message longer = composition("xyz");
  Message next = composition("q");
  Message stopped = composition("");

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
