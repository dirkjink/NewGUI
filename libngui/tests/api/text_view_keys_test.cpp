/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// A TextView in a running window, driven by the test kit as a user would:
// the keys that move and delete by words and lines, autoindent, selecting
// with the mouse by words and lines, input methods and the caret.

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

// What a text view shows: its text and its selection.
struct TextState {
  std::string text;
  std::int32_t start = -1;
  std::int32_t end = -1;

  bool operator==(const TextState&) const = default;
};

// The window point in the middle of byte \a offset of line \a line of the
// text view (7 pixels a byte, 14 a line, the text at (13, 11)).
gfx::Point at(std::int32_t offset, std::int32_t line = 0) {
  return {13 + (7.0F * static_cast<float>(offset)) + 2,
          11 + (14.0F * static_cast<float>(line)) + 5};
}

// The window point in the middle of byte \a offset of the text view
// "other".
gfx::Point other_at(std::int32_t offset) {
  return {13 + (7.0F * static_cast<float>(offset)) + 2, 121 + 5};
}

// A running application with a shown window "Edit" of 300 × 200 holding a
// text view "text" of 200 × 100 at (10, 10) with \a content and an empty
// one "other" of 200 × 40 at (10, 120), under the test kit's driver and the
// fixed text system. "text" is clicked once (focused, its window active)
// and the clock moved on, so that the next click is a single one.
class Editing {
 public:
  explicit Editing(std::string_view content)
      : app_("application/x-vnd.ngui-text-view-keys-test"), driver_(app_) {
    text::TextSystem::set_default(&text_);
    auto window = std::make_unique<Window>(gfx::Rect{100, 100, 400, 300},
                                           "Edit", WindowLook::titled);
    (void)window->use_backend(std::make_unique<test::PixelBackend>());
    auto view = std::make_unique<widgets::TextView>(
        gfx::Rect{10, 10, 210, 110}, "text", gfx::Rect{0, 0, 200, 100});
    view->set_text(content);
    (void)window->add_child(std::move(view));
    (void)window->add_child(std::make_unique<widgets::TextView>(
        gfx::Rect{10, 120, 210, 160}, "other", gfx::Rect{0, 0, 200, 40}));
    window->show();
    window_ = *Looper::run(std::move(window));
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
    ref_ = driver_.window("Edit");
    EXPECT_TRUE(driver_.click(ref_.find("text")).has_value());
    EXPECT_TRUE(driver_.advance(1s).has_value());
  }

  ~Editing() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    text::TextSystem::set_default(nullptr);
  }
  Editing(const Editing&) = delete;
  Editing& operator=(const Editing&) = delete;
  Editing(Editing&&) = delete;
  Editing& operator=(Editing&&) = delete;

  test::Driver& driver() { return driver_; }
  const text::TextSystem& text() const { return text_; }
  test::WindowRef& window() { return ref_; }

  // Posts \a message to the window.
  void post(const Message& message) {
    EXPECT_TRUE(window_.send_message(message).has_value());
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // Runs \a work with the text view \a name on its window's thread.
  void run(const std::function<void(widgets::TextView&)>& work,
           std::string_view name = "text") {
    EXPECT_TRUE(ref_.find(name)
                    .run([&work](View& view) {
                      work(dynamic_cast<widgets::TextView&>(view));
                    })
                    .has_value());
  }

  // Presses \a key with \a modifiers and waits until it is handled.
  void key(char key, ModifierFlags modifiers = {}) {
    EXPECT_TRUE(driver_.key(key, modifiers).has_value());
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // A click at \a where after the click time (a single click).
  void click(gfx::Point where) {
    EXPECT_TRUE(driver_.advance(1s).has_value());
    EXPECT_TRUE(test::Driver::click_at(ref_, where).has_value());
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // A mouse event \a what at \a where (window coordinates) as the
  // platform sends it, with \a modifiers.
  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             ModifierFlags modifiers = {}) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)add_modifiers(message, modifiers);
    post(message);
  }

  // The display list of the text view on white, as text.
  std::string drawn() {
    std::string dump;
    run([this, &dump](widgets::TextView& view) {
      view.set_view_color(gfx::Color{1, 1, 1, 1});
      const gfx::extension::Caps caps;
      dump =
          gfx::dump_text(*view.record_tree({.caps = caps,
                                            .palette = look::Palette::light(),
                                            .text = text_,
                                            .scale = 1}));
    });
    return dump;
  }

  // The bounds of the text view: where it is scrolled to.
  gfx::Rect bounds() {
    gfx::Rect bounds{0, 0, 0, 0};
    run([&bounds](widgets::TextView& view) { bounds = view.bounds(); });
    return bounds;
  }

  void select(std::int32_t start, std::int32_t end) {
    run([start, end](widgets::TextView& view) { view.select(start, end); });
  }

  TextState state(std::string_view name = "text") {
    TextState state;
    run(
        [&state](widgets::TextView& view) {
          state.text = view.text();
          view.get_selection(&state.start, &state.end);
        },
        name);
    return state;
  }

 private:
  test::TestEnvironment environment_;
  test::FixedTextSystem text_;
  Application app_;
  test::Driver driver_;
  Messenger window_;
  test::WindowRef ref_;
};

TEST(TextViewKeysTest, WordKeysDeleteWholeWords) {
  // What is tested: In "alpha beta, gamma delta" with the caret at the
  //   end: Command+Backspace twice; Control+Option+Backspace; Home, then
  //   Option+Delete and Command+Delete; then in "x  " with the caret after
  //   "x", Option+Delete; in "ab, " with the caret at the end,
  //   Command+Backspace.
  // Success criteria: Command+Backspace deletes the word before the caret
  //   ("delta"), then the white space and the word before it (" gamma"
  //   with the space before "delta": "alpha beta, "). With Control too it
  //   is a plain Backspace (the space). Option+Delete deletes the word
  //   after the caret and the character after it ("alpha "), Command+Delete
  //   the next ("beta,"). After "x", only white space follows: Option+Delete
  //   deletes it to the end. Command+Backspace after ", " deletes the
  //   punctuation and the word before it.
  // Why it matters: Deleting by words is how users edit text quickly, as
  //   in Haiku (the shortcuts the text view installs in its window).
  //
  // Given
  Editing editing("alpha beta, gamma delta");
  editing.click(at(23));

  // When
  editing.key(keys::backspace, Modifier::command);
  const TextState first = editing.state();
  editing.key(keys::backspace, Modifier::command);
  const TextState second = editing.state();
  editing.key(keys::backspace, Modifier::control | Modifier::option);
  const TextState plain = editing.state();
  editing.key(keys::home);
  editing.key(keys::del, Modifier::option);
  const TextState forward = editing.state();
  editing.key(keys::del, Modifier::command);
  const TextState next = editing.state();
  editing.run([](widgets::TextView& view) {
    view.set_text("x  ");
    view.select(1, 1);
  });
  editing.key(keys::del, Modifier::option);
  const TextState trailing = editing.state();
  editing.run([](widgets::TextView& view) {
    view.set_text("ab, ");
    view.select(4, 4);
  });
  editing.key(keys::backspace, Modifier::command);
  const TextState punctuation = editing.state();

  // Then
  EXPECT_EQ(first, (TextState{"alpha beta, gamma ", 18, 18}));
  EXPECT_EQ(second, (TextState{"alpha beta, ", 12, 12}));
  EXPECT_EQ(plain, (TextState{"alpha beta,", 11, 11}));
  EXPECT_EQ(forward, (TextState{"beta,", 0, 0}));
  EXPECT_EQ(next, (TextState{"", 0, 0}));
  EXPECT_EQ(trailing, (TextState{"x", 1, 1}));
  EXPECT_EQ(punctuation, (TextState{"", 0, 0}));
}

TEST(TextViewKeysTest, OptionArrowsGoToTheLinesEnds) {
  // What is tested: In "ab\ncd\nef" with the caret in "cd" (4): Option+Up
  //   twice; Option+Down twice; Command+Home, then Option+Up at the
  //   text's start; Command+End, then Option+Down at its end;
  //   Option+Shift+Up from there.
  // Success criteria: Option+Up goes to the start of the line (3) and
  //   stays there; Option+Down to its end (5) and stays; Command+Home and
  //   Command+End go to the text's ends (0, 8), where Option+Up and
  //   Option+Down stay. Option+Shift+Up selects from the line's start to
  //   the caret (6, 8).
  // Why it matters: Haiku's text views move to the line's ends with
  //   Option; editors rely on it.
  //
  // Given
  Editing editing("ab\ncd\nef");
  editing.click(at(1, 1));

  // When
  editing.key(keys::up_arrow, Modifier::option);
  const TextState up = editing.state();
  editing.key(keys::up_arrow, Modifier::option);
  const TextState up_again = editing.state();
  editing.key(keys::down_arrow, Modifier::option);
  const TextState down = editing.state();
  editing.key(keys::down_arrow, Modifier::option);
  const TextState down_again = editing.state();
  editing.key(keys::home, Modifier::command);
  editing.key(keys::up_arrow, Modifier::option);
  const TextState start_stays = editing.state();
  editing.key(keys::end, Modifier::command);
  editing.key(keys::down_arrow, Modifier::option);
  const TextState end_stays = editing.state();
  editing.key(keys::up_arrow, Modifier::option | Modifier::shift);
  const TextState selected = editing.state();

  // Then
  EXPECT_EQ(up.start, 3);
  EXPECT_EQ(up_again.start, 3);
  EXPECT_EQ(down.start, 5);
  EXPECT_EQ(down_again.start, 5);
  EXPECT_EQ(start_stays.start, 0);
  EXPECT_EQ(end_stays.start, 8);
  EXPECT_EQ(selected, (TextState{"ab\ncd\nef", 6, 8}));
}

TEST(TextViewKeysTest, ShiftKeysGrowShrinkAndCrossTheAnchor) {
  // What is tested: In "ab cd efgh" with "c" selected by Shift+Left from
  //   4 (the caret at 3): Option+Shift+Right; then with "d" selected by
  //   Shift+Right from 4 (the caret at 5): Option+Shift+Left; Shift+Down
  //   then Shift+Up in "ab\ncd\nef"; Up and Down with a selection;
  //   Shift+End then Shift+Home.
  // Success criteria: A word-wise move past the anchor makes the anchor
  //   the other end (Haiku): Option+Shift+Right from 3 with (3, 4)
  //   selects (4, 5); Option+Shift+Left from 5 with (4, 5) selects (3, 4).
  //   Shift+Down grows the selection to the next line, Shift+Up shrinks it
  //   back. Up with a selection goes to its start, Down to its end.
  //   Shift+End selects to the line's end, Shift+Home shrinks it back.
  // Why it matters: Extending and shrinking a selection with the keyboard
  //   must keep its anchor, as in every editor.
  //
  // Given
  Editing editing("ab cd efgh");
  editing.click(at(4));
  editing.key(keys::left_arrow, Modifier::shift);

  // When
  editing.key(keys::right_arrow, Modifier::option | Modifier::shift);
  const TextState crossed_forward = editing.state();
  editing.click(at(4));
  editing.key(keys::right_arrow, Modifier::shift);
  editing.key(keys::left_arrow, Modifier::option | Modifier::shift);
  const TextState crossed_backward = editing.state();
  editing.run([](widgets::TextView& view) {
    view.set_text("ab\ncd\nef");
    view.select(1, 1);
  });
  editing.key(keys::down_arrow, Modifier::shift);
  const TextState grown = editing.state();
  editing.key(keys::up_arrow, Modifier::shift);
  editing.key(keys::down_arrow, Modifier::shift);
  editing.key(keys::up_arrow);
  const TextState up = editing.state();
  editing.key(keys::down_arrow, Modifier::shift);
  editing.key(keys::down_arrow);
  const TextState down = editing.state();
  editing.key(keys::end, Modifier::shift);
  const TextState to_end = editing.state();
  editing.key(keys::home, Modifier::shift);
  const TextState back_home = editing.state();

  // Then
  EXPECT_EQ(crossed_forward.start, 4);
  EXPECT_EQ(crossed_forward.end, 5);
  EXPECT_EQ(crossed_backward.start, 3);
  EXPECT_EQ(crossed_backward.end, 4);
  EXPECT_EQ(grown.start, 1);
  EXPECT_EQ(grown.end, 4);
  EXPECT_EQ(up.start, 1);
  EXPECT_EQ(up.end, 1);
  EXPECT_EQ(down.start, 4);
  EXPECT_EQ(down.end, 4);
  EXPECT_EQ(to_end.start, 4);
  EXPECT_EQ(to_end.end, 5);
  EXPECT_EQ(back_home.start, 3);
  EXPECT_EQ(back_home.end, 4);
}

TEST(TextViewKeysTest, AutoindentKeepsTheIndentOfTheLine) {
  // What is tested: With set_autoindent(true): Enter at the end of "  ab";
  //   of "\tx"; of "y"; Enter in the middle of "  cd" (after "c").
  // Success criteria: The new line begins with the white space the line
  //   began with ("  ab\n  ", "\tx\n\t"), none for "y". In the middle, only
  //   the white space before the caret is repeated and the rest of the
  //   line follows it ("  c\n  d").
  // Why it matters: Editors of code and lists keep the indent (Haiku's
  //   SetAutoindent()).
  //
  // Given
  Editing editing("");
  editing.run([](widgets::TextView& view) { view.set_autoindent(true); });
  const auto enter_after = [&editing](std::string_view text,
                                      std::int32_t offset) {
    editing.run([&](widgets::TextView& view) {
      view.set_text(text);
      view.select(offset, offset);
    });
    editing.key(keys::enter);
    return editing.state();
  };

  // When
  const TextState spaces = enter_after("  ab", 4);
  const TextState tab = enter_after("\tx", 2);
  const TextState none = enter_after("y", 1);
  const TextState middle = enter_after("  cd", 3);

  // Then
  EXPECT_EQ(spaces, (TextState{"  ab\n  ", 7, 7}));
  EXPECT_EQ(tab, (TextState{"\tx\n\t", 4, 4}));
  EXPECT_EQ(none, (TextState{"y\n", 2, 2}));
  EXPECT_EQ(middle, (TextState{"  c\n  d", 6, 6}));
}

TEST(TextViewKeysTest, MultipleClicksDragByWordsAndLines) {
  // What is tested: In "aa bb cc\ndd ee\nff": a double click on "bb", the
  //   second press dragged forward to "dd"; then a triple click on the
  //   first line, the third press dragged down to the last line; then a
  //   double click on "ee" dragged back to "aa".
  // Success criteria: Dragged after a double click the selection grows by
  //   whole words from the word clicked (3, 11); after a triple click by
  //   whole lines (0, 17); backwards from "ee" it reaches the start of
  //   "aa" and the end of "ee" (0, 14).
  // Why it matters: Selecting words or lines by dragging after a double or
  //   triple click is how users select prose quickly, as in Haiku.
  //
  // Given
  Editing editing("aa bb cc\ndd ee\nff");
  const test::WindowRef& window = editing.window();

  // When
  editing.click(at(4));
  ASSERT_TRUE(test::Driver::drag(window, at(4), at(1, 1)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());
  const TextState words = editing.state();
  editing.click(at(1));
  ASSERT_TRUE(test::Driver::click_at(window, at(1)).has_value());
  ASSERT_TRUE(test::Driver::drag(window, at(1), at(1, 2)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());
  const TextState lines = editing.state();
  editing.click(at(4, 1));
  ASSERT_TRUE(test::Driver::drag(window, at(4, 1), at(0)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());
  const TextState backwards = editing.state();

  // Then
  EXPECT_EQ(words.start, 3);
  EXPECT_EQ(words.end, 11);
  EXPECT_EQ(lines.start, 0);
  EXPECT_EQ(lines.end, 17);
  EXPECT_EQ(backwards.start, 0);
  EXPECT_EQ(backwards.end, 14);
}

// An input method event with \a opcode to the window; for
// input_method_changed with \a text, \a confirmed and the selection's start
// (no end).
Message input_method(std::int32_t opcode, std::string_view text = {},
                     bool confirmed = false) {
  Message message(msg_input_method_event);
  (void)message.add_int32("be:opcode", opcode);
  if (opcode == input_method_changed) {
    (void)message.add_string("be:string", text);
    (void)message.add_bool("be:confirmed", confirmed);
    (void)message.add_int32("be:selection", 0);
  }
  return message;
}

TEST(TextViewKeysTest, AnInputMethodComposesAtTheCaret) {
  // What is tested: In "abcd" with the caret at 2: input_method_started
  //   (twice); a change without "be:string"; "xy" composed with two clauses
  //   (the second without an end) and a selection without an end; a
  //   location request; "abxycd" selected from 3 to 5 (into the
  //   composition and beyond), then "xyz" composed; all selected, then "q"
  //   confirmed; "k" composed, then Left and "m" typed; input_method_stopped
  //   without a composition; an unknown opcode; read-only, "zz" composed.
  // Success criteria: Starting and the change without text change nothing.
  //   The composition is inserted at the caret ("abxycd"); a new one
  //   replaces it at its place whatever is selected ("abxyzcd"); confirmed
  //   text replaces it as typed ("abqcd", the caret after "q"). Keys of
  //   the input method (Left) are its own; a typed letter ends the
  //   composition and is inserted ("abqmcd"). The rest changes nothing.
  // Why it matters: Chinese, Japanese and Korean are typed through input
  //   methods; their text must land where the caret was, whatever the
  //   user selects meanwhile.
  //
  // Given
  Editing editing("abcd");
  editing.click(at(2));

  // When
  editing.post(input_method(input_method_started));
  editing.post(input_method(input_method_started));
  Message without_text(msg_input_method_event);
  (void)without_text.add_int32("be:opcode", input_method_changed);
  editing.post(without_text);
  const TextState nothing = editing.state();
  Message clauses = input_method(input_method_changed, "xy");
  (void)clauses.add_int32("be:clause_start", 0);
  (void)clauses.add_int32("be:clause_end", 1);
  (void)clauses.add_int32("be:clause_start", 1);
  editing.post(clauses);
  editing.post(input_method(input_method_location_request));
  const TextState composed = editing.state();
  editing.select(3, 5);
  editing.post(input_method(input_method_changed, "xyz"));
  const TextState recomposed = editing.state();
  editing.select(0, 7);
  editing.post(input_method(input_method_changed, "q", true));
  const TextState confirmed = editing.state();
  editing.post(input_method(input_method_changed, "k"));
  editing.key(keys::left_arrow);
  const TextState left = editing.state();
  editing.key('m');
  const TextState typed = editing.state();
  editing.post(input_method(input_method_stopped));
  editing.post(input_method(99));
  editing.run([](widgets::TextView& view) { view.make_editable(false); });
  editing.post(input_method(input_method_changed, "zz"));
  const TextState read_only = editing.state();

  // Then
  EXPECT_EQ(nothing, (TextState{"abcd", 2, 2}));
  EXPECT_EQ(composed, (TextState{"abxycd", 4, 4}));
  EXPECT_EQ(recomposed, (TextState{"abxyzcd", 5, 5}));
  EXPECT_EQ(confirmed, (TextState{"abqcd", 3, 3}));
  EXPECT_EQ(left, (TextState{"abqkcd", 4, 4}));
  EXPECT_EQ(typed, (TextState{"abqmcd", 4, 4}));
  EXPECT_EQ(read_only, (TextState{"abqmcd", 4, 4}));
}

TEST(TextViewKeysTest, WordShortcutsAreLeftToAnInputMethodThatComposes) {
  // What is tested: In "alpha beta" with the caret before "beta", an input
  //   method composes "xy": Command+Backspace, then Option+Delete; then the
  //   composition stops and Command+Backspace is pressed again.
  // Success criteria: While the input method composes, both shortcuts
  //   change nothing ("alpha xybeta", the caret after "xy"). After the
  //   composition, Command+Backspace deletes the word before the caret
  //   ("beta").
  // Why it matters: Backspace and Delete belong to the input method while
  //   it composes, and the text view leaves the plain keys alone. With
  //   Command or Option they came as shortcuts and deleted text under the
  //   composition, whose offsets then pointed at the user's own text.
  //
  // Given
  Editing editing("alpha beta");
  editing.click(at(6));

  // When
  editing.post(input_method(input_method_changed, "xy"));
  editing.key(keys::backspace, Modifier::command);
  const TextState backward = editing.state();
  editing.key(keys::del, Modifier::option);
  const TextState forward = editing.state();
  editing.post(input_method(input_method_stopped));
  editing.key(keys::backspace, Modifier::command);
  const TextState after = editing.state();

  // Then
  EXPECT_EQ(backward, (TextState{"alpha xybeta", 8, 8}));
  EXPECT_EQ(forward, (TextState{"alpha xybeta", 8, 8}));
  EXPECT_EQ(after, (TextState{"beta", 0, 0}));
}

TEST(TextViewKeysTest, DroppedTextKeepsItsStyles) {
  // What is tested: Both text views stylable; "plain bold" with "bold"
  //   red; "bold" selected and dragged into "other".
  // Success criteria: "other" gets "bold" in red (the runs travel with
  //   the drag as "application/x-vnd.Be-text_run_array"); "text" keeps its
  //   text (a drop into another view copies).
  // Why it matters: Styled text moved between documents keeps its look,
  //   as in Haiku's StyledEdit.
  //
  // Given
  Editing editing("plain bold");
  editing.run([](widgets::TextView& view) { view.set_stylable(true); },
              "other");
  editing.run([](widgets::TextView& view) {
    view.set_stylable(true);
    const gfx::Color red{1, 0, 0, 1};
    view.set_font_and_color(6, 10, nullptr, text::font_all, &red);
    view.select(6, 10);
  });

  // When
  ASSERT_TRUE(
      test::Driver::drag(editing.window(), at(7), other_at(0)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());
  gfx::Color color{0, 0, 0, 0};
  editing.run(
      [&color](widgets::TextView& view) {
        view.get_font_and_color(1, nullptr, &color);
      },
      "other");

  // Then
  EXPECT_EQ(editing.state("other").text, "bold");
  EXPECT_EQ(editing.state().text, "plain bold");
  EXPECT_EQ(color, (gfx::Color{1, 0, 0, 1}));
}

TEST(TextViewKeysTest, AFilteredDropKeepsTheStylesOfWhatIsLeft) {
  // What is tested: Both text views stylable, "other" with
  //   disallow_char('o'); "plain bold" with "bold" red; "bold" selected and
  //   dragged into "other".
  // Success criteria: "other" gets "bld" in red: the filter takes the "o"
  //   out and the runs move with the text that is left.
  // Why it matters: A drop and a paste go through the same filter
  //   (disallow_char()); the drop lost all its styles as soon as one
  //   character was filtered, a paste moved them.
  //
  // Given
  Editing editing("plain bold");
  editing.run(
      [](widgets::TextView& view) {
        view.set_stylable(true);
        view.disallow_char('o');
      },
      "other");
  editing.run([](widgets::TextView& view) {
    view.set_stylable(true);
    const gfx::Color red{1, 0, 0, 1};
    view.set_font_and_color(6, 10, nullptr, text::font_all, &red);
    view.select(6, 10);
  });

  // When
  ASSERT_TRUE(
      test::Driver::drag(editing.window(), at(7), other_at(0)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());
  gfx::Color first{0, 0, 0, 0};
  gfx::Color last{0, 0, 0, 0};
  editing.run(
      [&first, &last](widgets::TextView& view) {
        view.get_font_and_color(0, nullptr, &first);
        view.get_font_and_color(2, nullptr, &last);
      },
      "other");

  // Then
  EXPECT_EQ(editing.state("other").text, "bld");
  EXPECT_EQ(first, (gfx::Color{1, 0, 0, 1}));
  EXPECT_EQ(last, (gfx::Color{1, 0, 0, 1}));
}

TEST(TextViewKeysTest, ADragShowsWhereTheTextWouldGo) {
  // What is tested: "bold" of "plain bold" pressed, then the mouse moved
  //   with the button held to the start of the empty view "other" (in
  //   steps, as a user drags); "other" drawn while the drag is over it;
  //   then the release.
  // Success criteria: "other" draws a caret one pixel wide where the text
  //   would go (its start, x 3 to 4, the line's height); the release drops
  //   "bold" there.
  // Why it matters: Users see where a drop lands before they let go
  //   (Haiku's _DragCaret()).
  //
  // Given
  Editing editing("plain bold");
  editing.select(6, 10);

  // When
  editing.mouse(msg_mouse_down, at(7), 1);
  editing.mouse(msg_mouse_moved, at(9), 1);
  editing.mouse(msg_mouse_moved, other_at(2), 1);
  editing.mouse(msg_mouse_moved, other_at(0), 1);
  std::string dump;
  editing.run(
      [&editing, &dump](widgets::TextView& view) {
        view.set_view_color(gfx::Color{1, 1, 1, 1});
        const gfx::extension::Caps caps;
        dump =
            gfx::dump_text(*view.record_tree({.caps = caps,
                                              .palette = look::Palette::light(),
                                              .text = editing.text(),
                                              .scale = 1}));
      },
      "other");
  editing.mouse(msg_mouse_up, other_at(0), 0);

  // Then
  EXPECT_NE(dump.find("FillRect rect=[3 1 4 14]"), std::string::npos) << dump;
  EXPECT_EQ(editing.state("other").text, "bold");
}

TEST(TextViewKeysTest, AMovedSelectionIsRedone) {
  // What is tested: In "one two three", "two" dragged behind "three";
  //   undo(); undo() again; undo_state() after the drop and after the
  //   undo.
  // Success criteria: The drop moves the text ("one  threetwo"), its undo
  //   state is UndoState::drop; undo restores the text, the second undo
  //   (redo) moves it again.
  // Why it matters: Redo after an undone drag is what users expect of
  //   Edit ▸ Redo (Haiku's DropUndoBuffer).
  //
  // Given
  Editing editing("one two three");
  editing.select(4, 7);

  // When
  ASSERT_TRUE(test::Driver::drag(editing.window(), at(5), at(13)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());
  const TextState moved = editing.state();
  widgets::UndoState state = widgets::UndoState::unavailable;
  editing.run([&state](widgets::TextView& view) {
    state = view.undo_state(nullptr);
    view.undo(nullptr);
  });
  const TextState undone = editing.state();
  bool is_redo = false;
  editing.run([&is_redo](widgets::TextView& view) {
    (void)view.undo_state(&is_redo);
    view.undo(nullptr);
  });
  const TextState redone = editing.state();

  // Then
  EXPECT_EQ(moved.text, "one  threetwo");
  EXPECT_EQ(state, widgets::UndoState::drop);
  EXPECT_EQ(undone.text, "one two three");
  EXPECT_TRUE(is_redo);
  EXPECT_EQ(redone.text, "one  threetwo");
}

TEST(TextViewKeysTest, ADropThatCannotBeTakenChangesNothing) {
  // What is tested: "bold" of "plain bold" dragged into "other", which
  //   disallows each of its letters; then into "other" allowing them but
  //   limited to 2 bytes, then to 4.
  // Success criteria: The first two times "other" stays empty: nothing is
  //   left of the filtered text, and the whole text does not fit. The third
  //   drop, the same way, puts "bold" in. "text" keeps its text.
  // Why it matters: The limits of a field (forbidden characters, a
  //   maximum length) hold for drops as for typing.
  //
  // Given
  Editing editing("plain bold");
  editing.run(
      [](widgets::TextView& view) {
        for (const char c : std::string_view("bold")) {
          view.disallow_char(static_cast<std::uint32_t>(c));
        }
      },
      "other");
  editing.select(6, 10);

  // When
  ASSERT_TRUE(
      test::Driver::drag(editing.window(), at(7), other_at(0)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());
  const TextState filtered = editing.state("other");
  editing.run(
      [](widgets::TextView& view) {
        for (const char c : std::string_view("bold")) {
          view.allow_char(static_cast<std::uint32_t>(c));
        }
        view.set_max_bytes(2);
      },
      "other");
  editing.select(6, 10);
  ASSERT_TRUE(editing.driver().advance(1s).has_value());
  ASSERT_TRUE(
      test::Driver::drag(editing.window(), at(7), other_at(0)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());
  const TextState too_long = editing.state("other");
  editing.run([](widgets::TextView& view) { view.set_max_bytes(4); }, "other");
  editing.select(6, 10);
  ASSERT_TRUE(editing.driver().advance(1s).has_value());
  ASSERT_TRUE(
      test::Driver::drag(editing.window(), at(7), other_at(0)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());
  const TextState fits = editing.state("other");

  // Then
  EXPECT_EQ(filtered.text, "");
  EXPECT_EQ(too_long.text, "");
  EXPECT_EQ(fits.text, "bold");
  EXPECT_EQ(editing.state().text, "plain bold");
}

TEST(TextViewKeysTest, ADropLosesTheDisallowedCodePoints) {
  // What is tested: "a", U+00E9 (two bytes of UTF-8), "b", U+20AC (three
  //   bytes) and "c" selected in "text" and dragged into "other", which has
  //   disallow_char(0xE9) and disallow_char(0x20AC).
  // Success criteria: "other" gets "abc"; "text" keeps its text (a drop
  //   into another view copies).
  // Why it matters: disallow_char() names code points, for a drop as for
  //   typing and a paste; the filter compared single bytes, which never
  //   matched a character above U+007F, so both characters arrived.
  //
  // Given
  const std::string content =
      "a\xC3\xA9"
      "b\xE2\x82\xAC"
      "c";
  Editing editing(content);
  editing.run(
      [](widgets::TextView& view) {
        view.disallow_char(0xE9);
        view.disallow_char(0x20AC);
      },
      "other");
  editing.select(0, 8);

  // When
  ASSERT_TRUE(
      test::Driver::drag(editing.window(), at(3), other_at(0)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());

  // Then
  EXPECT_EQ(editing.state("other").text, "abc");
  EXPECT_EQ(editing.state().text, content);
}

TEST(TextViewKeysTest, HiddenTextIsNotDraggedOut) {
  // What is tested: "text" hides its typing (hide_typing()) and holds
  //   "secret", all of it selected; the mouse is pressed in the selection,
  //   moved into "other" and released there.
  // Success criteria: "other" stays empty and "text" keeps "secret": the
  //   press begins no drag.
  // Why it matters: A password must not leave its field by a gesture of the
  //   user (ADR-067): cut and copy are refused, but the drag put the clear
  //   text into the drag message, which also reaches other applications.
  //
  // Given
  Editing editing("");
  editing.run([](widgets::TextView& view) {
    view.hide_typing(true);
    view.set_text("secret");
    view.select(0, 6);
  });

  // When
  ASSERT_TRUE(
      test::Driver::drag(editing.window(), at(2), other_at(0)).has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());

  // Then
  EXPECT_EQ(editing.state("other").text, "");
  EXPECT_EQ(editing.state().text, "secret");
}

TEST(TextViewKeysTest, TheCaretBlinksAndFollowsTheSettings) {
  // What is tested: In "abcd" with the caret at 2 (the fixed text
  //   system: at x 17, 14 high), the display list of the text view: as
  //   clicked; 500 ms later; 500 ms more; made read-only; then not
  //   selectable either; then with "ab" selected and made not selectable.
  // Success criteria: The caret, a black line [17 1 18 15], is drawn after
  //   the click, not 500 ms later, again after 1 s (it blinks). A
  //   read-only view that can select shows it; one that can neither edit
  //   nor select does not. A selection is not drawn while the view cannot
  //   select.
  // Why it matters: The caret shows where typing goes; read-only text
  //   should not pretend to take typing.
  //
  // Given
  Editing editing("abcd");
  editing.click(at(2));
  const auto drawn = [&editing] { return editing.drawn(); };
  const std::string caret = "FillRect rect=[17 1 18 15]";

  // When
  const std::string clicked = drawn();
  ASSERT_TRUE(editing.driver().advance(500ms).has_value());
  const std::string blinked = drawn();
  ASSERT_TRUE(editing.driver().advance(500ms).has_value());
  const std::string back = drawn();
  editing.run([](widgets::TextView& view) { view.make_editable(false); });
  const std::string read_only = drawn();
  editing.run([](widgets::TextView& view) { view.make_selectable(false); });
  const std::string inert = drawn();
  editing.run([](widgets::TextView& view) {
    view.make_selectable(true);
    view.select(0, 2);
    view.make_selectable(false);
  });
  const std::string hidden_selection = drawn();

  // Then
  EXPECT_NE(clicked.find(caret), std::string::npos) << clicked;
  EXPECT_EQ(blinked.find(caret), std::string::npos) << blinked;
  EXPECT_NE(back.find(caret), std::string::npos) << back;
  EXPECT_NE(read_only.find(caret), std::string::npos) << read_only;
  EXPECT_EQ(inert.find(caret), std::string::npos) << inert;
  EXPECT_EQ(hidden_selection.find("FillRect rect=[3 1 17 15]"),
            std::string::npos)
      << hidden_selection;
}

TEST(TextViewKeysTest, ScrollBarsFollowTheText) {
  // What is tested: A text view of 200 × 100 in a scroll view with both
  //   bars, in a window (not running), given 20 lines.
  // Success criteria: The vertical bar's range is the text's height (21
  //   lines of 14, with the empty one after the last line break, and the
  //   insets of 1: 296) less the view's 100, its proportion 100 / 296; the
  //   horizontal bar's range is 0 (the lines wrap at the view's width), its
  //   proportion 1.
  // Why it matters: The scroll bars show how much of the text is in sight
  //   and let the user scroll through the rest.
  //
  // Given
  test::FixedTextSystem fixed;
  const test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 300, 200}, "scroll");
  auto owned = std::make_unique<widgets::TextView>(
      gfx::Rect{0, 0, 200, 100}, "text", gfx::Rect{0, 0, 200, 100});
  widgets::TextView* view = owned.get();
  (void)window.add_child(std::make_unique<widgets::ScrollView>(
      "scroll", std::move(owned), follow_left_top, ViewFlags{}, true, true));
  std::string lines;
  for (int i = 0; i < 20; i++) {
    lines += "line " + std::to_string(i) + "\n";
  }

  // When
  view->set_text(lines);
  const float vertical_min =
      view->scroll_bar(layout::Orientation::vertical)->range().min;
  const float vertical_max =
      view->scroll_bar(layout::Orientation::vertical)->range().max;
  const float horizontal_min =
      view->scroll_bar(layout::Orientation::horizontal)->range().min;
  const float horizontal_max =
      view->scroll_bar(layout::Orientation::horizontal)->range().max;
  const float vertical_proportion =
      view->scroll_bar(layout::Orientation::vertical)->proportion();
  const float horizontal_proportion =
      view->scroll_bar(layout::Orientation::horizontal)->proportion();

  // Then
  EXPECT_EQ(vertical_min, 0);
  EXPECT_EQ(vertical_max, 196);
  EXPECT_FLOAT_EQ(vertical_proportion, 100.0F / 296.0F);
  EXPECT_EQ(horizontal_min, 0);
  EXPECT_EQ(horizontal_max, 0);
  EXPECT_FLOAT_EQ(horizontal_proportion, 1.0F);
}

TEST(TextViewKeysTest, ShiftExtendsTheSelectionAfterMultipleClicks) {
  // What is tested: In "aa bb cc\ndd ee\nff": a click on "bb", a second
  //   press there with Shift, moved to "dd"; later a click, a second click
  //   and a third press with Shift on "aa", moved to "ff"; later a single
  //   click, (3, 17) selected and a press with Shift at 1.
  // Success criteria: With Shift the second press keeps the start of the
  //   selection it extends: words from "bb" to "dd" (3, 11); the third
  //   press lines from the first to the last (0, 17); a single Shift+press
  //   before the selection extends it to there, keeping its end (1, 17).
  // Why it matters: Shift+click extends a selection in every editor,
  //   also by words and lines after a double or triple click (Haiku).
  //
  // Given
  Editing editing("aa bb cc\ndd ee\nff");

  // When
  editing.click(at(4));
  editing.mouse(msg_mouse_down, at(4), 1, Modifier::shift);
  editing.mouse(msg_mouse_moved, at(1, 1), 1, Modifier::shift);
  editing.mouse(msg_mouse_up, at(1, 1), 0, Modifier::shift);
  const TextState words = editing.state();
  editing.click(at(1));
  ASSERT_TRUE(test::Driver::click_at(editing.window(), at(1)).has_value());
  editing.mouse(msg_mouse_down, at(1), 1, Modifier::shift);
  editing.mouse(msg_mouse_moved, at(1, 2), 1, Modifier::shift);
  editing.mouse(msg_mouse_up, at(1, 2), 0, Modifier::shift);
  const TextState lines = editing.state();
  editing.click(at(8));
  editing.select(3, 17);
  ASSERT_TRUE(editing.driver().advance(1s).has_value());
  editing.mouse(msg_mouse_down, at(1), 1, Modifier::shift);
  editing.mouse(msg_mouse_moved, at(1), 1, Modifier::shift);
  editing.mouse(msg_mouse_up, at(1), 0, Modifier::shift);
  const TextState extended = editing.state();

  // Then
  EXPECT_EQ(words.start, 3);
  EXPECT_EQ(words.end, 11);
  EXPECT_EQ(lines.start, 0);
  EXPECT_EQ(lines.end, 17);
  EXPECT_EQ(extended.start, 1);
  EXPECT_EQ(extended.end, 17);
}

TEST(TextViewKeysTest, AFifthQuickClickStartsTheCountOver) {
  // What is tested: Six clicks on "bb" of "aa bb cc" without time passing.
  // Success criteria: After the fifth the count starts over, so the sixth
  //   is a single click again: the caret at the click (4), nothing
  //   selected.
  // Why it matters: Clicking on and on must not leave the view in a
  //   multiple click for ever (Haiku counts up to three).
  //
  // Given
  Editing editing("aa bb cc");
  editing.click(at(4));

  // When
  for (int i = 0; i < 5; i++) {
    ASSERT_TRUE(test::Driver::click_at(editing.window(), at(4)).has_value());
  }
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());

  // Then
  EXPECT_EQ(editing.state(), (TextState{"aa bb cc", 4, 4}));
}

TEST(TextViewKeysTest, ViewsThatCannotSelectOrEditIgnoreClicks) {
  // What is tested: "text" (with "abc") made not selectable, clicked at 1
  //   and "z" typed; then neither editable nor selectable, after a click
  //   into "other", clicked.
  // Success criteria: A view that edits but cannot select takes the focus
  //   and typing at its caret, but no selection ("zabc", reported as (0,
  //   0)). One that does neither does not take the focus from "other".
  // Why it matters: Labels made of text views must not steal the focus;
  //   a field without selection still takes typing (Haiku).
  //
  // Given
  Editing editing("abc");
  editing.run([](widgets::TextView& view) {
    view.select(0, 0);
    view.make_selectable(false);
  });

  // When
  editing.click(at(1));
  editing.key('z');
  const TextState unselectable = editing.state();
  editing.run([](widgets::TextView& view) { view.make_editable(false); });
  editing.click(other_at(0));
  editing.click(at(1));
  const bool other_focused = editing.window().find("other").has_focus();

  // Then
  EXPECT_EQ(unselectable, (TextState{"zabc", 0, 0}));
  EXPECT_TRUE(other_focused);
}

TEST(TextViewKeysTest, TheCaretGoesWithTheWindowsActivation) {
  // What is tested: "abcd" with the caret at 2; the window deactivated,
  //   then activated again (msg_window_activated).
  // Success criteria: Inactive the caret is not drawn; active again it is.
  // Why it matters: Only the active window shows where typing goes.
  //
  // Given
  Editing editing("abcd");
  editing.click(at(2));
  const std::string caret = "FillRect rect=[17 1 18 15]";
  Message deactivated(msg_window_activated);
  (void)deactivated.add_bool("active", false);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);

  // When
  editing.post(deactivated);
  const std::string inactive = editing.drawn();
  editing.post(activated);
  const std::string active = editing.drawn();

  // Then
  EXPECT_EQ(inactive.find(caret), std::string::npos) << inactive;
  EXPECT_NE(active.find(caret), std::string::npos) << active;
}

TEST(TextViewKeysTest, LongLinesScrollSideways) {
  // What is tested: 20 lines of 35 bytes (245 pixels, wider than the view's
  //   200), not wrapping: End and Home; then a press on the text, the mouse
  //   moved 30 pixels right of the view and the clock on by 25 ms, then
  //   30 pixels left of it and on, then scrolled down and the mouse above
  //   the view and on.
  // Success criteria: End scrolls right so that the line's end is in sight
  //   (the text's right edge at the view's), Home back to 0. While
  //   selecting, the view scrolls towards the mouse: right, then back left
  //   to 0, then up from where it was scrolled to.
  // Why it matters: Lines longer than the view must be reachable by the
  //   keyboard and by selecting with the mouse.
  //
  // Given
  Editing editing("");
  std::string lines;
  for (int i = 0; i < 20; i++) {
    lines += "line " + std::to_string(i) + (i < 10 ? " " : "") +
             " is long enough to scroll it\n";
  }
  editing.run([&lines](widgets::TextView& view) {
    view.set_word_wrap(false);
    view.set_text(lines);
    view.select(0, 0);
  });

  // When
  editing.key(keys::end);
  const gfx::Rect at_end = editing.bounds();
  editing.key(keys::home);
  const gfx::Rect at_home = editing.bounds();
  editing.mouse(msg_mouse_down, at(2), 1);
  editing.mouse(msg_mouse_moved, {240, 20}, 1);
  ASSERT_TRUE(editing.driver().advance(25ms).has_value());
  const gfx::Rect right = editing.bounds();
  editing.mouse(msg_mouse_moved, {-20, 20}, 1);
  ASSERT_TRUE(editing.driver().advance(25ms).has_value());
  ASSERT_TRUE(editing.driver().advance(25ms).has_value());
  const gfx::Rect left = editing.bounds();
  editing.mouse(msg_mouse_up, {-20, 20}, 0);
  editing.run([](widgets::TextView& view) { view.scroll_to({0, 100}); });
  editing.mouse(msg_mouse_down, at(2, 1), 1);
  editing.mouse(msg_mouse_moved, {20, 0}, 1);
  ASSERT_TRUE(editing.driver().advance(25ms).has_value());
  const gfx::Rect up = editing.bounds();
  editing.mouse(msg_mouse_up, {20, 0}, 0);

  // Then
  EXPECT_EQ(at_end.x0, 51);  // with the insets, 3 on each side
  EXPECT_EQ(at_home.x0, 0);
  EXPECT_EQ(right.x0, 31);
  EXPECT_EQ(left.x0, 0);
  EXPECT_EQ(up.y0, 90);
}

TEST(TextViewKeysTest, ShortTextDoesNotScrollWhileSelecting) {
  // What is tested: "ab\ncd" (two lines, in sight); a press on "a", the
  //   mouse moved 30 pixels below the view, the clock on by 25 ms.
  // Success criteria: The view does not scroll; the selection reaches the
  //   end of the text.
  // Why it matters: Text that fits needs no scrolling (Haiku's
  //   _PerformAutoScrolling()).
  //
  // Given
  Editing editing("ab\ncd");

  // When
  editing.mouse(msg_mouse_down, at(0), 1);
  editing.mouse(msg_mouse_moved, {20, 140}, 1);
  ASSERT_TRUE(editing.driver().advance(25ms).has_value());
  const gfx::Rect bounds = editing.bounds();
  editing.mouse(msg_mouse_up, {20, 140}, 0);

  // Then
  EXPECT_EQ(bounds.y0, 0);
  EXPECT_EQ(editing.state(), (TextState{"ab\ncd", 0, 5}));
}

TEST(TextViewKeysTest, ATinyMoveInTheSelectionIsAClick) {
  // What is tested: "two" of "one two three" selected; pressed in it,
  //   moved by one pixel (the same byte), released.
  // Success criteria: No drag begins; the release places the caret where
  //   it was pressed (5) and the text stays.
  // Why it matters: A shaky click into a selection must not start a drag
  //   (Haiku waits for 3 pixels or another byte).
  //
  // Given
  Editing editing("one two three");
  editing.select(4, 7);

  // When
  editing.mouse(msg_mouse_down, at(5), 1);
  editing.mouse(msg_mouse_moved, {at(5).x + 1, at(5).y}, 1);
  editing.mouse(msg_mouse_up, {at(5).x + 1, at(5).y}, 0);

  // Then
  EXPECT_EQ(editing.state(), (TextState{"one two three", 5, 5}));
}

TEST(TextViewKeysTest, DeletingAfterTypingIsUndoneAsOneChange) {
  // What is tested: "abc" typed, Home, Delete, undo(); then Delete twice
  //   more at the start and undo().
  // Success criteria: Delete removes "a" ("bc"); undo brings it back
  //   ("abc"). Two Deletes in a row are undone together ("abc" again).
  // Why it matters: Undo after deleting is what users expect; Haiku
  //   collects forward deletions in one typing undo.
  //
  // Given
  Editing editing("");
  ASSERT_TRUE(editing.driver().type("abc").has_value());
  ASSERT_TRUE(editing.driver().wait_for_idle().has_value());

  // When
  editing.key(keys::home);
  editing.key(keys::del);
  const TextState deleted = editing.state();
  editing.run([](widgets::TextView& view) { view.undo(nullptr); });
  const TextState undone = editing.state();
  editing.key(keys::home);
  editing.key(keys::del);
  editing.key(keys::del);
  const TextState twice = editing.state();
  editing.run([](widgets::TextView& view) { view.undo(nullptr); });
  const TextState both_undone = editing.state();

  // Then
  EXPECT_EQ(deleted.text, "bc");
  EXPECT_EQ(undone.text, "abc");
  EXPECT_EQ(twice.text, "c");
  EXPECT_EQ(both_undone.text, "abc");
}

TEST(TextViewKeysTest, TextDroppedFromOutsideIsUndoneAndRedone) {
  // What is tested: " world" dropped from another application at the end
  //   of "Hello"; undo(); undo() again.
  // Success criteria: The drop inserts the text ("Hello world"); undo takes
  //   it out, redo inserts it again at the same place.
  // Why it matters: Redo of a drop from outside must not move other text
  //   (Haiku's DropUndoBuffer, not internal).
  //
  // Given
  Editing editing("Hello");
  const auto drop = [&editing](std::uint32_t what, std::string_view text) {
    Message message(what);
    (void)message.add_point("where", at(5));
    if (!text.empty()) {
      (void)message.add_string("text", text);
    }
    editing.post(message);
  };

  // When
  drop(msg_drop_begin, {});
  drop(msg_drop_text, " world");
  drop(msg_drop_complete, {});
  const TextState dropped = editing.state();
  editing.run([](widgets::TextView& view) { view.undo(nullptr); });
  const TextState undone = editing.state();
  editing.run([](widgets::TextView& view) { view.undo(nullptr); });
  const TextState redone = editing.state();

  // Then
  EXPECT_EQ(dropped.text, "Hello world");
  EXPECT_EQ(undone.text, "Hello");
  EXPECT_EQ(redone, (TextState{"Hello world", 5, 11}));
}

TEST(TextViewKeysTest, ADropIsRedoneWhereItWentInAViewThatCannotSelect) {
  // What is tested: "Hello" in a text view that can be edited but not
  //   selected, its caret at the start: " world" dropped from another
  //   application at the end; undo(); undo() again.
  // Success criteria: The drop goes in where it was dropped ("Hello
  //   world"); undo takes it out, and the redo puts it back at the same
  //   place.
  // Why it matters: The redo selected the place of the drop and inserted at
  //   the selection. A view that cannot be selected ignores select(), so
  //   the text went in at the caret (" worldHello").
  //
  // Given
  Editing editing("Hello");
  editing.select(0, 0);
  editing.run([](widgets::TextView& view) { view.make_selectable(false); });
  const auto drop = [&editing](std::uint32_t what, std::string_view text) {
    Message message(what);
    (void)message.add_point("where", at(5));
    if (!text.empty()) {
      (void)message.add_string("text", text);
    }
    editing.post(message);
  };

  // When
  drop(msg_drop_begin, {});
  drop(msg_drop_text, " world");
  drop(msg_drop_complete, {});
  const std::string dropped = editing.state().text;
  editing.run([](widgets::TextView& view) { view.undo(nullptr); });
  const std::string undone = editing.state().text;
  editing.run([](widgets::TextView& view) { view.undo(nullptr); });
  const std::string redone = editing.state().text;

  // Then
  EXPECT_EQ(dropped, "Hello world");
  EXPECT_EQ(undone, "Hello");
  EXPECT_EQ(redone, "Hello world");
}

TEST(TextViewKeysTest, TypingWithoutUndoAndASelectionBackwards) {
  // What is tested: A text view "hello world" without undo: "X" typed at
  //   5, then Backspace, then Delete; Option+Left at offset 1; Shift+Left
  //   twice from 5, then the selection as assistive technology reads it.
  // Success criteria: The keys edit as with undo ("helloX world", "hello
  //   world", "helloworld") and nothing can be undone. Option+Left from 1
  //   goes to the start (0). The backward selection is 3 to 5 with the
  //   caret at 3: its anchor is character 5, its focus character 3.
  // Why it matters: Undo is optional (Haiku's SetDoesUndo()); screen
  //   readers follow the end of the selection the caret is at.
  //
  // Given
  Editing editing("hello world");
  editing.run([](widgets::TextView& view) { view.set_does_undo(false); });

  // When
  editing.select(5, 5);
  editing.key('X');
  const TextState typed = editing.state();
  editing.key(keys::backspace);
  const TextState erased = editing.state();
  editing.key(keys::del);
  const TextState deleted = editing.state();
  widgets::UndoState undo = widgets::UndoState::typing;
  editing.run(
      [&undo](widgets::TextView& view) { undo = view.undo_state(nullptr); });
  editing.select(1, 1);
  editing.key(keys::left_arrow, Modifier::option);
  const TextState word_start = editing.state();
  editing.select(5, 5);
  editing.key(keys::left_arrow, Modifier::shift);
  editing.key(keys::left_arrow, Modifier::shift);
  const TextState backwards = editing.state();
  accessibility::AccessibleInfo info;
  editing.run(
      [&info](widgets::TextView& view) { view.get_accessible_info(&info); });

  // Then
  EXPECT_EQ(typed, (TextState{"helloX world", 6, 6}));
  EXPECT_EQ(erased, (TextState{"hello world", 5, 5}));
  EXPECT_EQ(deleted, (TextState{"helloworld", 5, 5}));
  EXPECT_EQ(undo, widgets::UndoState::unavailable);
  EXPECT_EQ(word_start, (TextState{"helloworld", 0, 0}));
  EXPECT_EQ(backwards, (TextState{"helloworld", 3, 5}));
  ASSERT_TRUE(info.text_selection.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked it
  EXPECT_EQ(info.text_selection->anchor.character, 5);
  EXPECT_EQ(info.text_selection->focus.character, 3);
  // NOLINTEND(bugprone-unchecked-optional-access)
}

TEST(TextViewKeysTest, TheWindowsOwnShortcutsWin) {
  // What is tested: The focused text view "hello" loses the focus; the
  //   window gets a shortcut of its own for Command+Left; the view is
  //   clicked again (focused) and Command+Left pressed with the caret at
  //   4.
  // Success criteria: The view leaves the window's shortcut as it is: the
  //   window still has it, and Command+Left does not move the caret to the
  //   line's start (it stays at 4).
  // Why it matters: An application's shortcuts come before the text
  //   view's navigation keys.
  //
  // Given
  Editing editing("hello");
  editing.run([](widgets::TextView& view) { view.make_focus(false); });
  editing.run([](widgets::TextView& view) {
    view.window()->add_shortcut(keys::left_arrow, Modifier::command,
                                std::make_unique<Message>(0x6e677531));
  });

  // When
  editing.click(at(2));
  editing.select(4, 4);
  editing.key(keys::left_arrow, Modifier::command);
  const TextState after = editing.state();
  bool kept = false;
  editing.run([&kept](widgets::TextView& view) {
    kept = view.window()->has_shortcut(keys::left_arrow, Modifier::command);
  });

  // Then
  EXPECT_EQ(after, (TextState{"hello", 4, 4}));
  EXPECT_TRUE(kept);
}

TEST(TextViewKeysTest, AShortcutAddedWhileFocusedOutlastsTheFocus) {
  // What is tested: While the text view "hello" has the focus (and with it
  //   its own Command+Left shortcut), the window gets a shortcut of its own
  //   for Command+Left; then the view loses the focus.
  // Success criteria: The window still has the shortcut for Command+Left.
  // Why it matters: Losing the focus removed every key the view had taken,
  //   including those the application had taken over in the meantime: its
  //   shortcut was gone.
  //
  // Given
  Editing editing("hello");
  editing.run([](widgets::TextView& view) {
    view.window()->add_shortcut(keys::left_arrow, Modifier::command,
                                std::make_unique<Message>(0x6e677531));
  });

  // When
  editing.run([](widgets::TextView& view) { view.make_focus(false); });
  bool kept = false;
  editing.run([&kept](widgets::TextView& view) {
    kept = view.window()->has_shortcut(keys::left_arrow, Modifier::command);
  });

  // Then
  EXPECT_TRUE(kept);
}

TEST(TextViewKeysTest, AViewThatCannotBeSelectedEditsWithoutHighlighting) {
  // What is tested: The focused text view "hello" with 1 to 3 selected
  //   made unselectable, its text set to "abc"; selectable again with 1 to
  //   2 selected, unselectable, 1 to 2 erased; then read-only, its word
  //   wrap turned off and the caret's blink time passed; the result drawn.
  // Success criteria: The text changes as asked ("abc", then "ac"); the
  //   unselectable, read-only view draws no caret and no highlight (only
  //   its background and text).
  // Why it matters: Programs turn selecting off and on at any time (Haiku's
  //   MakeSelectable()); a view that cannot be selected must not show a
  //   selection or a caret.
  //
  // Given
  Editing editing("hello");
  editing.select(1, 3);

  // When
  editing.run([](widgets::TextView& view) {
    view.make_selectable(false);
    view.set_text("abc");
  });
  const TextState replaced = editing.state();
  editing.run([](widgets::TextView& view) {
    view.make_selectable(true);
    view.select(1, 2);
    view.make_selectable(false);
    view.erase(1, 2);
    view.make_editable(false);
    view.set_word_wrap(false);
  });
  const TextState erased = editing.state();
  EXPECT_TRUE(editing.driver().advance(2s).has_value());
  const std::string dump = editing.drawn();

  // Then
  EXPECT_EQ(replaced.text, "abc");
  EXPECT_EQ(erased.text, "ac");
  // the background is the only rectangle
  EXPECT_EQ(dump.find("FillRect"), dump.rfind("FillRect")) << dump;
  EXPECT_NE(dump.find("FillRect rect=[0 0 200 100]"), std::string::npos)
      << dump;
}

TEST(TextViewKeysTest, ControlAndEdgesTurnWordAndLineKeysIntoPlainOnes) {
  // What is tested: In "  ab cd\nef": Option+Control+Up from 9 and
  //   Option+Control+Down back; Option+Control+Left and Right from 9;
  //   Home at a line's start, End at the text's end, Page Up at its start
  //   and Page Down at its end; then in "   b" Option+Left from 3 and in
  //   "a  b" from 3; then with autoindent "x" typed, "é" typed and Enter
  //   inside the indent of "  ab" (at 1).
  // Success criteria: With Control the word and line moves of Option are
  //   plain moves: Up and Down go by a line (to 1 and back to 9), Left and
  //   Right by a character (8, 9). Keys at the edge they go to stay (8,
  //   10, 0, 10). Option+Left over spaces only goes to the start (0); over
  //   spaces after a word to the word's start (0). Autoindent copies only
  //   the indent before the caret (one space): " \n" is inserted.
  // Why it matters: Haiku's BTextView takes Option for words and lines only
  //   without Control; keys at an edge must not move anything.
  //
  // Given
  Editing editing("  ab cd\nef");
  const ModifierFlags option_control =
      ModifierFlags(Modifier::option) | Modifier::control;

  // When
  editing.select(9, 9);
  editing.key(keys::up_arrow, option_control);
  const TextState up = editing.state();
  editing.key(keys::down_arrow, option_control);
  const TextState down = editing.state();
  editing.key(keys::left_arrow, option_control);
  const TextState left = editing.state();
  editing.key(keys::right_arrow, option_control);
  const TextState right = editing.state();
  editing.select(8, 8);
  editing.key(keys::home);
  const TextState home = editing.state();
  editing.select(10, 10);
  editing.key(keys::end);
  const TextState end = editing.state();
  editing.select(0, 0);
  editing.key(keys::page_up);
  const TextState page_up = editing.state();
  editing.select(10, 10);
  editing.key(keys::page_down);
  const TextState page_down = editing.state();
  editing.run([](widgets::TextView& view) { view.set_text("   b"); });
  editing.select(3, 3);
  editing.key(keys::left_arrow, Modifier::option);
  const TextState spaces = editing.state();
  editing.run([](widgets::TextView& view) { view.set_text("a  b"); });
  editing.select(3, 3);
  editing.key(keys::left_arrow, Modifier::option);
  const TextState after_word = editing.state();
  editing.run([](widgets::TextView& view) {
    view.set_text("  ab");
    view.set_autoindent(true);
  });
  editing.select(4, 4);
  editing.key('x');
  EXPECT_TRUE(editing.driver()
                  .type(editing.window().find("text"), "\xc3\xa9")
                  .has_value());
  editing.select(1, 1);
  editing.key(keys::enter);
  const TextState indented = editing.state();

  // Then
  EXPECT_EQ(up.start, 1);
  EXPECT_EQ(down.start, 9);
  EXPECT_EQ(left.start, 8);
  EXPECT_EQ(right.start, 9);
  EXPECT_EQ(home.start, 8);
  EXPECT_EQ(end.start, 10);
  EXPECT_EQ(page_up.start, 0);
  EXPECT_EQ(page_down.start, 10);
  EXPECT_EQ(spaces, (TextState{"   b", 0, 0}));
  EXPECT_EQ(after_word, (TextState{"a  b", 0, 0}));
  EXPECT_EQ(indented.text, " \n  abx\xc3\xa9");
  EXPECT_EQ(indented.start, 3);
}

TEST(TextViewKeysTest, ShiftKeysThatCannotMoveKeepTheSelection) {
  // What is tested: In "ab\ncd": Shift+Page Up and Shift+Home from the
  //   start (caret at 0, nothing selected), Shift+Page Down and Shift+End
  //   from the end (caret at 5); then the alignment set to right and to
  //   center.
  // Success criteria: Keys that cannot move the caret leave the selection
  //   empty where it was (0 to 0, 5 to 5). The text keeps its contents
  //   under either alignment, and the first line's start moves right
  //   (right) and back left of it (center).
  // Why it matters: Haiku's BTextView extends a selection only when the
  //   caret moves; at the edges nothing must be selected by accident.
  //
  // Given
  Editing editing("ab\ncd");

  // When
  editing.select(0, 0);
  editing.key(keys::page_up, Modifier::shift);
  editing.key(keys::home, Modifier::shift);
  const TextState at_start = editing.state();
  editing.select(5, 5);
  editing.key(keys::page_down, Modifier::shift);
  editing.key(keys::end, Modifier::shift);
  const TextState at_end = editing.state();
  float left = 0;
  float right = 0;
  float center = 0;
  editing.run([&](widgets::TextView& view) {
    left = view.point_at(0).x;
    view.set_alignment(layout::HorizontalAlignment::right);
    right = view.point_at(0).x;
    view.set_alignment(layout::HorizontalAlignment::center);
    center = view.point_at(0).x;
  });

  // Then
  EXPECT_EQ(at_start, (TextState{"ab\ncd", 0, 0}));
  EXPECT_EQ(at_end, (TextState{"ab\ncd", 5, 5}));
  EXPECT_GT(right, left);
  EXPECT_GT(center, left);
  EXPECT_LT(center, right);
}

// Which items of the popup menus open in the window of \a view are
// enabled, by label.
std::vector<std::string> enabled_items(const widgets::TextView& view) {
  std::vector<std::string> enabled;
  const Window* window = view.window();
  for (std::int32_t p = 0; p < window->count_popups(); p++) {
    // the popup's root frames the menu
    const View* frame = window->popup_at(p);
    const auto* menu =
        frame->count_children() > 0
            ? dynamic_cast<const widgets::Menu*>(frame->child_at(0))
            : nullptr;
    for (std::int32_t i = 0; menu != nullptr && i < menu->count_items(); i++) {
      const widgets::MenuItem* item = menu->item_at(i);
      if (item->is_enabled() && !item->label().empty()) {
        enabled.emplace_back(item->label());
      }
    }
  }
  return enabled;
}

TEST(TextViewKeysTest, TheContextMenuOffersWhatTheViewCanDo) {
  // What is tested: The context menu of the focused text view "hello"
  //   (the Menu key), the system clipboard cleared before (a change of
  //   it): read-only with all the text selected; editable with "!" typed
  //   at the end; and after that typing is undone.
  // Success criteria: Read-only with everything selected only Copy is
  //   enabled. After typing, Undo, Paste and Select all are; after
  //   undoing, Redo, Paste and Select all.
  // Why it matters: The menu must not offer what the view cannot do
  //   (Haiku's _ShowContextMenu()).
  //
  // Given
  Clipboard& clipboard = Clipboard::system();
  if (clipboard.lock()) {
    (void)clipboard.clear();
    (void)clipboard.commit();
    clipboard.unlock();
  }
  const auto open_menu = [](std::string_view content,
                            const std::function<void(Editing&)>& prepare) {
    Editing editing(content);
    prepare(editing);
    // the Menu key
    Message menu_key(msg_key_down);
    (void)menu_key.add_int32("key", keys::menu_key_code);
    (void)menu_key.add_string("bytes", "");
    (void)menu_key.add_int32("modifiers", 0);
    editing.post(menu_key);
    std::vector<std::string> enabled;
    editing.run(
        [&enabled](widgets::TextView& view) { enabled = enabled_items(view); });
    return enabled;
  };

  // When
  const std::vector<std::string> read_only =
      open_menu("hello", [](Editing& editing) {
        editing.run([](widgets::TextView& view) {
          view.make_editable(false);
          view.select_all();
        });
      });
  const std::vector<std::string> typed =
      open_menu("hello", [](Editing& editing) {
        editing.select(5, 5);
        editing.key('!');
      });
  const std::vector<std::string> undone =
      open_menu("hello", [](Editing& editing) {
        editing.select(5, 5);
        editing.key('!');
        editing.run([](widgets::TextView& view) { view.undo(nullptr); });
      });

  // Then
  EXPECT_EQ(read_only, (std::vector<std::string>{"Copy"}));
  EXPECT_EQ(typed, (std::vector<std::string>{"Undo", "Paste", "Select all"}));
  EXPECT_EQ(undone, (std::vector<std::string>{"Redo", "Paste", "Select all"}));
}

TEST(TextViewKeysTest, AWordOfOneLetterIsAWord) {
  // What is tested: "abc x" with the caret at its end: Option+Left, then
  //   Command+Backspace from the end again; "abc \u00e9" (two bytes) and
  //   Option+Left from its end.
  // Success criteria: The caret goes to 4, before the last word; the deletion
  //   leaves "abc ".
  // Why it matters: The search began two characters before the caret: it
  //   skipped a last word of one letter and deleted "abc x" whole (defect
  //   analysis 2026-12-23T20-33-14, finding 6).
  //
  // Given
  Editing editing("abc x");

  // When
  editing.select(5, 5);
  editing.key(keys::left_arrow, Modifier::option);
  const TextState moved = editing.state();
  editing.select(5, 5);
  editing.key(keys::backspace, Modifier::command);
  const TextState deleted = editing.state();
  editing.run([](widgets::TextView& view) { view.set_text("abc \u00e9"); });
  editing.select(6, 6);
  editing.key(keys::left_arrow, Modifier::option);
  const TextState two_bytes = editing.state();

  // Then
  EXPECT_EQ(moved.start, 4);
  EXPECT_EQ(deleted, (TextState{"abc ", 4, 4}));
  EXPECT_EQ(two_bytes.start, 4);
}

}  // namespace
