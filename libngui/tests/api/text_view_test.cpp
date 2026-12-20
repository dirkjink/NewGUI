/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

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

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_set_text = four_char_code("STXT");
constexpr std::uint32_t msg_hide = four_char_code("HIDE");
constexpr std::uint32_t msg_delete_range = four_char_code("DELR");

// A window with a text view of 200 × 100 at (10, 10), focused; its text
// begins at (13, 11) in the window (insets 3 and 1). It answers msg_ask with
// the text, the selection and the number of lines, sets the text for
// msg_set_text and deletes "from" to "to" for msg_delete_range (as application
// code would).
class TextWindow : public Window {
 public:
  TextWindow() : Window({0, 0, 300, 200}, "text") {
    auto view = std::make_unique<widgets::TextView>(
        gfx::Rect{10, 10, 210, 110}, "text", gfx::Rect{0, 0, 200, 100});
    view_ = dynamic_cast<widgets::TextView*>(add_child(std::move(view)));
    view_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what == msg_set_text) {
      view_->set_text(message->get_string("text", ""));
      return;
    }
    if (message->what == msg_hide) {
      view_->hide_typing(message->get_bool("hide", true));
      return;
    }
    if (message->what == msg_delete_range) {
      view_->erase(message->get_int32("from", 0), message->get_int32("to", 0));
      return;
    }
    if (message->what == msg_undo) {
      // as a menu item targeting the focus would
      view_->message_received(message);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    std::int32_t start = 0;
    std::int32_t end = 0;
    view_->get_selection(&start, &end);
    (void)reply.add_string("text", view_->text());
    (void)reply.add_int32("start", start);
    (void)reply.add_int32("end", end);
    (void)reply.add_int32("lines", view_->count_lines());
    (void)reply.add_bool("hidden", view_->is_typing_hidden());
    (void)reply.add_float("top", view_->bounds().y0);
    (void)reply.add_int32("popups", count_popups());
    (void)message->send_reply(reply);
  }

 private:
  widgets::TextView* view_ = nullptr;
};

struct TextState {
  std::string text;
  std::int32_t start = -1;
  std::int32_t end = -1;
  std::int32_t lines = 0;
  bool hidden = false;
  float top = 0;
  std::int32_t popups = 0;
};

// The fixed text system for the duration of a test, and a running
// TextWindow, activated.
class RunningText {
 public:
  RunningText() {
    text::TextSystem::set_default(&text_);
    window_ = *Looper::run(std::make_unique<TextWindow>());
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    EXPECT_TRUE(window_.send_message(activated).has_value());
  }

  ~RunningText() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
  }
  RunningText(const RunningText&) = delete;
  RunningText& operator=(const RunningText&) = delete;
  RunningText(RunningText&&) = delete;
  RunningText& operator=(RunningText&&) = delete;

  void key(std::string_view bytes, ModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void type(std::string_view text) {
    for (const char c : text) {
      key(std::string(1, c));
    }
  }

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             ModifierFlags modifiers = {}) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void click(gfx::Point where, ModifierFlags modifiers = {}) {
    mouse(msg_mouse_down, where, 1, modifiers);
    mouse(msg_mouse_up, where, 0, modifiers);
  }

  void send(std::uint32_t what) {
    EXPECT_TRUE(window_.send_message(Message(what)).has_value());
  }

  void compose(std::string_view text, bool confirmed = false) {
    Message message(msg_input_method_event);
    if (text.empty() && !confirmed) {
      (void)message.add_int32("be:opcode", input_method_stopped);
    } else {
      (void)message.add_int32("be:opcode", input_method_changed);
      (void)message.add_string("be:string", text);
      (void)message.add_bool("be:confirmed", confirmed);
      (void)message.add_int32("be:selection", 0);
      (void)message.add_int32("be:selection",
                              static_cast<std::int32_t>(text.size()));
    }
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void hide(bool hide) {
    Message message(msg_hide);
    (void)message.add_bool("hide", hide);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void delete_range(std::int32_t from, std::int32_t to) {
    Message message(msg_delete_range);
    (void)message.add_int32("from", from);
    (void)message.add_int32("to", to);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void set_text(std::string_view text) {
    Message message(msg_set_text);
    (void)message.add_string("text", text);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  TextState ask() {
    Message reply;
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    return {.text = std::string(reply.get_string("text", "?")),
            .start = reply.get_int32("start", -1),
            .end = reply.get_int32("end", -1),
            .lines = reply.get_int32("lines", 0),
            .hidden = reply.get_bool("hidden", false),
            .top = reply.get_float("top", -1),
            .popups = reply.get_int32("popups", -1)};
  }

 private:
  test::FixedTextSystem text_;
  Messenger window_;
};

// The window point in the middle of the byte \a offset of line \a line
// (7 pixels per byte, 14 per line, text at (13, 11)).
gfx::Point at(std::int32_t offset, std::int32_t line = 0) {
  return {13 + (7.0F * static_cast<float>(offset)) + 2,
          11 + (14.0F * static_cast<float>(line)) + 5};
}

TEST(TextViewTest, TheKeyboardEditsTheText) {
  // What is tested: Typing "Hello world" into a focused text view of an
  // active window; Left five times; Shift+Right five times; typing
  // "there"; Command+Left; Backspace; End, Home, Shift+End; Command+A;
  // Delete; Enter between two lines and Up.
  // Success criteria: The text and the caret follow as in Haiku: Left
  // moves the caret before "world" (6); Shift+Right selects "world"
  // (6, 11), which the typed text replaces; Command+Left (a shortcut the
  // view installs, the window keeps Command keys) goes to the start of
  // "there"; Backspace removes the space before it; Home and End go to
  // the line's ends, Shift+End selects to the end; Command+A selects all,
  // Delete removes it; Enter makes two lines, Up goes to the first.
  // Why it matters: A text view is used with the keyboard first.
  //
  // Given
  RunningText text;

  // When / Then
  text.type("Hello world");
  EXPECT_EQ(text.ask().text, "Hello world");
  for (int i = 0; i < 5; i++) {
    text.key("\x1c");
  }
  EXPECT_EQ(text.ask().start, 6);
  for (int i = 0; i < 5; i++) {
    text.key("\x1d", Modifier::shift);
  }
  const TextState selected = text.ask();
  EXPECT_EQ(selected.start, 6);
  EXPECT_EQ(selected.end, 11);
  text.type("there");
  EXPECT_EQ(text.ask().text, "Hello there");
  text.key("\x1c", Modifier::command);
  EXPECT_EQ(text.ask().start, 6);
  text.key("\x08");
  const TextState backspaced = text.ask();
  EXPECT_EQ(backspaced.text, "Hellothere");
  EXPECT_EQ(backspaced.start, 5);
  text.key("\x04");
  EXPECT_EQ(text.ask().start, 10);
  text.key("\x01");
  EXPECT_EQ(text.ask().start, 0);
  text.key("\x04", Modifier::shift);
  const TextState to_end = text.ask();
  EXPECT_EQ(to_end.start, 0);
  EXPECT_EQ(to_end.end, 10);
  text.key("\x1d");
  text.key("a", Modifier::command);
  const TextState all = text.ask();
  EXPECT_EQ(all.start, 0);
  EXPECT_EQ(all.end, 10);
  text.key("\x7f");
  EXPECT_EQ(text.ask().text, "");
  text.type("ab");
  text.key("\n");
  text.type("cd");
  const TextState two_lines = text.ask();
  EXPECT_EQ(two_lines.text, "ab\ncd");
  EXPECT_EQ(two_lines.lines, 2);
  text.key("\x1e");
  EXPECT_EQ(text.ask().start, 2);
}

TEST(TextViewTest, TheMouseSelects) {
  // What is tested: With a ManualClock, in "one two three\nfour": a click
  // in "two"; a second click there at once; a third; a click later; a
  // Shift+click into the second line; a click into that selection; a
  // press in "one" dragged to "three" and released.
  // Success criteria: A click places the caret where it hits (between
  // the bytes nearest to the point); a double click selects the word
  // (4, 7); a triple click the line with its line break (0, 14); a click
  // after the click time is a single click again; Shift extends the
  // selection from the caret; a click in the selection places the caret
  // there; dragging selects from the press to the release.
  // Why it matters: Selecting with the mouse works as in Haiku.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningText text;
    text.set_text("one two three\nfour");

    // When / Then
    text.click(at(5));
    const TextState clicked = text.ask();
    EXPECT_EQ(clicked.start, 5);
    EXPECT_EQ(clicked.end, 5);
    text.click(at(5));
    const TextState word = text.ask();
    EXPECT_EQ(word.start, 4);
    EXPECT_EQ(word.end, 7);
    text.click(at(5));
    const TextState line = text.ask();
    EXPECT_EQ(line.start, 0);
    EXPECT_EQ(line.end, 14);
    clock.advance(1s);
    text.click(at(1));
    EXPECT_EQ(text.ask().end, 1);
    clock.advance(1s);
    text.click(at(2, 1), Modifier::shift);
    const TextState extended = text.ask();
    EXPECT_EQ(extended.start, 1);
    EXPECT_EQ(extended.end, 16);
    clock.advance(1s);
    // a click in the selection ends it (a press there and a move would
    // drag it)
    text.click(at(1));
    const TextState collapsed = text.ask();
    clock.advance(1s);
    text.mouse(msg_mouse_down, at(1), 1);
    text.mouse(msg_mouse_moved, at(10), 1);
    text.mouse(msg_mouse_up, at(10), 0);
    const TextState dragged = text.ask();
    EXPECT_EQ(collapsed.start, 1);
    EXPECT_EQ(collapsed.end, 1);
    EXPECT_EQ(dragged.start, 1);
    EXPECT_EQ(dragged.end, 10);
  }
  Clock::set_default(nullptr);
}

TEST(TextViewTest, LimitsWrappingAndGeometry) {
  // What is tested: A text view (not in a window) of 100 × 50 with the
  // fixed text system: a text wider than a line; then without word wrap;
  // set_max_bytes(5) on "abcdefgh"; disallow_char('x'); right alignment;
  // Autoindent.
  // Success criteria: The text wraps within the text rect (100 minus
  // insets of 3 each side, 94 wide) and point_at() and offset_at() agree;
  // without wrapping it is one line and the text rect as wide as the
  // text; set_max_bytes() cuts the text to 5 bytes and inserting beyond
  // does nothing; right aligned, the line ends at the text rect's right
  // edge.
  // Why it matters: Text fields depend on these settings (a maximum
  // length, forbidden characters, alignment).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView view({0, 0, 100, 50}, "view", {0, 0, 100, 50});

  // When
  view.set_text("aaaa bbbb cccc dddd");
  const std::int32_t wrapped_lines = view.count_lines();
  const gfx::Rect wrapped_rect = view.text_rect();
  const gfx::Point point = view.point_at(10);
  const std::int32_t hit = view.offset_at({point.x + 1, point.y + 1});
  view.set_word_wrap(false);
  const std::int32_t unwrapped_lines = view.count_lines();
  const float unwrapped_width = view.text_rect().width();
  view.set_text("abcdefgh");
  view.set_max_bytes(5);
  const std::string cut(view.text());
  view.insert("z");
  const std::string full(view.text());
  view.set_word_wrap(true);
  view.set_alignment(layout::HorizontalAlignment::right);
  const gfx::Point end = view.point_at(5);

  // Then
  EXPECT_EQ(wrapped_rect, (gfx::Rect{3, 1, 97, wrapped_rect.y1}));
  EXPECT_GT(wrapped_lines, 1);
  EXPECT_EQ(hit, 10);
  EXPECT_EQ(unwrapped_lines, 1);
  EXPECT_EQ(unwrapped_width, 7 * 19);
  EXPECT_EQ(cut, "abcde");
  EXPECT_EQ(full, "abcde");
  EXPECT_EQ(end.x, 97);
  text::TextSystem::set_default(nullptr);
}

// A text view whose lines may begin only at \a only.
class OneBreakTextView : public widgets::TextView {
 public:
  explicit OneBreakTextView(std::int32_t only)
      : widgets::TextView({0, 0, 120, 50}, "view", {0, 0, 120, 50}),
        only_(only) {}

  [[nodiscard]] bool can_end_line(std::int32_t offset) override {
    return offset == only_;
  }

 private:
  std::int32_t only_;
};

TEST(TextViewTest, ASubclassChoosesWhereLinesBreak) {
  // What is tested: "aaaa bbbb cccc dddd" in a text view of 120 (16
  // characters of the fixed text system per line) with the default
  // can_end_line(), and in a subclass that lets a line begin only at 5;
  // the default's answer for 5 and 2 afterwards.
  // Success criteria: By default the second line begins at 15 (UAX #14,
  // after the last space that fits); in the subclass at 5, although more
  // would fit. Afterwards the default tells the laid-out lines: 5 may
  // begin a line, 2 (inside a word) not.
  // Why it matters: Haiku's code overrides can_end_line() to break lines its
  // own way (code, paths); NewGUI breaks by UAX #14 and asks the hook.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView plain({0, 0, 120, 50}, "view", {0, 0, 120, 50});
  OneBreakTextView chosen(5);

  // When
  plain.set_text("aaaa bbbb cccc dddd");
  chosen.set_text("aaaa bbbb cccc dddd");
  const std::int32_t plain_second = plain.offset_at(1);
  const std::int32_t chosen_second = chosen.offset_at(1);
  const bool at_five = plain.can_end_line(5);
  const bool at_two = plain.can_end_line(2);

  // Then
  EXPECT_EQ(plain.count_lines(), 2);
  EXPECT_EQ(plain_second, 15);
  EXPECT_EQ(chosen.count_lines(), 2);
  EXPECT_EQ(chosen_second, 5);
  EXPECT_TRUE(at_five);
  EXPECT_FALSE(at_two);
  text::TextSystem::set_default(nullptr);
}

// The "text/plain" of the system clipboard.
std::string clipboard_text() {
  Clipboard& clipboard = Clipboard::system();
  std::string text;
  if (clipboard.lock()) {
    if (auto data = clipboard.data()->find_data("text/plain", TypeCode::mime)) {
      text.assign(ngui::test::byte_pointer<char>(data->data()), data->size());
    }
    clipboard.unlock();
  }
  return text;
}

TEST(TextViewTest, TheClipboardAndUndo) {
  // What is tested: In a focused text view: "Hello world" typed, "world"
  // selected with Shift+Left and copied (Command+C), the caret moved to
  // the end, pasted (Command+V), undone and redone (msg_undo); then all
  // selected and cut (Command+X), undone; then "abc" typed, undone and
  // redone.
  // Success criteria: Command+C puts "world" on the system clipboard as
  // "text/plain"; Command+V inserts it at the caret; undo restores the
  // text before the paste and the caret, redo pastes again. Cutting
  // empties the text and puts it on the clipboard; undo brings it back.
  // Typing is undone as one change and redone.
  // Why it matters: Cut, copy, paste and undo are what users expect of
  // every text field (Haiku's UndoBuffer).
  //
  // Given
  RunningText text;
  text.type("Hello world");

  // When / Then
  for (int i = 0; i < 5; i++) {
    text.key("\x1c", Modifier::shift);
  }
  text.key("c", Modifier::command);
  EXPECT_EQ(text.ask().end, 11);
  EXPECT_EQ(clipboard_text(), "world");
  text.key("\x1d");
  text.key("v", Modifier::command);
  EXPECT_EQ(text.ask().text, "Hello worldworld");
  text.send(msg_undo);
  const TextState undone = text.ask();
  EXPECT_EQ(undone.text, "Hello world");
  EXPECT_EQ(undone.start, 11);
  text.send(msg_undo);
  EXPECT_EQ(text.ask().text, "Hello worldworld");
  text.key("a", Modifier::command);
  text.key("x", Modifier::command);
  EXPECT_EQ(text.ask().text, "");
  EXPECT_EQ(clipboard_text(), "Hello worldworld");
  text.send(msg_undo);
  EXPECT_EQ(text.ask().text, "Hello worldworld");
  text.set_text("");
  text.type("abc");
  text.send(msg_undo);
  EXPECT_EQ(text.ask().text, "");
  text.send(msg_undo);
  EXPECT_EQ(text.ask().text, "abc");
}

TEST(TextViewTest, SelectingScrollsTowardsTheMouse) {
  // What is tested: With a ManualClock, a text of 20 lines in the view of
  // 100 pixels (7 lines): pressed on the first line and moved 30 pixels
  // below the view, then the clock on by 25 ms twice with the mouse
  // still; released, the clock on again; then in another view with a
  // text that fits, the same.
  // Success criteria: Each 25 ms the view scrolls down by the mouse's
  // distance to its bottom (Haiku's _PerformAutoScrolling()) and the
  // selection grows to the line under the mouse, one step behind the
  // scrolling as in Haiku; after the release it stays. A text that fits
  // does not scroll.
  // Why it matters: Selecting more than the view shows needs the view to
  // follow the mouse, as in Haiku.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningText text;
    std::string lines;
    for (int i = 0; i < 20; i++) {
      lines += "line " + std::to_string(i) + "\n";
    }
    text.set_text(lines);
    const gfx::Point below{20, 110 + 30};

    // When
    text.mouse(msg_mouse_down, at(1), 1);
    text.mouse(msg_mouse_moved, below, 1);
    const TextState moved = text.ask();
    clock.advance(25ms);
    const TextState once = text.ask();
    clock.advance(25ms);
    const TextState twice = text.ask();
    text.mouse(msg_mouse_up, below, 0);
    (void)text.ask();
    clock.advance(100ms);
    const TextState released = text.ask();
    RunningText short_text;
    short_text.set_text("short");
    short_text.mouse(msg_mouse_down, at(1), 1);
    short_text.mouse(msg_mouse_moved, below, 1);
    clock.advance(100ms);
    const TextState fits = short_text.ask();
    short_text.mouse(msg_mouse_up, below, 0);

    // Then
    EXPECT_EQ(moved.top, 0);
    EXPECT_GT(once.top, 0);
    EXPECT_GT(twice.top, once.top);
    EXPECT_EQ(twice.start, 1);
    EXPECT_GT(twice.end, once.end);
    EXPECT_GE(once.end, moved.end);
    EXPECT_EQ(released.top, twice.top);
    EXPECT_EQ(released.end, twice.end);
    EXPECT_EQ(fits.top, 0);
  }
  Clock::set_default(nullptr);
}

TEST(TextViewTest, TheContextMenuEdits) {
  // What is tested: "one two" with "two" selected (a double click); a
  // secondary click into it, then Down and Enter; again, then Enter; then
  // with nothing selected and nothing to undo, a secondary click and
  // Escape.
  // Success criteria: The secondary click opens a menu (one popup) and
  // keeps the selection; with Undo and Redo disabled, Down from the top
  // goes to Cut, which cuts "two" to the clipboard and closes the menu.
  // Undo (now enabled, the first item) brings it back. Escape closes the
  // menu without a change.
  // Why it matters: Haiku's text views have this menu; a secondary click
  // must not select or move the caret.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningText text;
    text.set_text("one two");
    text.click(at(5));
    text.click(at(5));

    // When
    text.mouse(msg_mouse_down, at(5), 2);
    text.mouse(msg_mouse_up, at(5), 0);
    const TextState opened = text.ask();
    text.key(std::string(1, keys::down_arrow));
    text.key(std::string(1, keys::enter));
    const TextState cut = text.ask();
    const std::string clipped = clipboard_text();
    clock.advance(1s);
    text.mouse(msg_mouse_down, at(2), 2);
    text.mouse(msg_mouse_up, at(2), 0);
    text.key(std::string(1, keys::enter));
    const TextState undone = text.ask();
    clock.advance(1s);
    text.mouse(msg_mouse_down, at(2), 2);
    text.mouse(msg_mouse_up, at(2), 0);
    const TextState again = text.ask();
    text.key(std::string(1, keys::escape));
    const TextState escaped = text.ask();

    // Then
    EXPECT_EQ(opened.popups, 1);
    EXPECT_EQ(opened.start, 4);
    EXPECT_EQ(opened.end, 7);
    EXPECT_EQ(cut.text, "one ");
    EXPECT_EQ(cut.popups, 0);
    EXPECT_EQ(clipped, "two");
    EXPECT_EQ(undone.text, "one two");
    EXPECT_EQ(again.popups, 1);
    EXPECT_EQ(escaped.popups, 0);
    EXPECT_EQ(escaped.text, "one two");
  }
  Clock::set_default(nullptr);
}

TEST(TextViewTest, AResizableTextFitsItsContainer) {
  // What is tested: A text view filling a container of 100 pixels at x 50
  // (it follows all sides), made resizable with that container; "abc",
  // then "abcdef"; centered, "abcdefgh"; aligned right, "abcdefghij"; then
  // make_resizable(false) and "abcdefghijkl".
  // Success criteria: Resizable turns wrapping off. The container is as
  // wide as the text with its insets: 21 pixels more for three more bytes
  // (7 each), at x 50 while left aligned; centered it grows by 14 and
  // moves left by 7; aligned right it moves left by its growth of 14. Not
  // resizable, its frame stays.
  // Why it matters: Haiku's MakeResizable(), as Tracker's rename field
  // uses it: the field grows with what is typed.
  //
  // Given
  const test::TestEnvironment environment;
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-text-resizable-test");
  test::Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{0, 0, 300, 100}, "fit",
                                        WindowLook::titled);
  auto box = std::make_unique<View>(gfx::Rect{50, 10, 150, 40}, "box",
                                    follow_left_top, ViewFlags{});
  auto view = std::make_unique<widgets::TextView>(
      gfx::Rect{0, 0, 100, 30}, "text", gfx::Rect{0, 0, 100, 30}, follow_all);
  View* box_view = owned->add_child(std::move(box));
  auto* text_view =
      dynamic_cast<widgets::TextView*>(box_view->add_child(std::move(view)));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  test::WindowRef ref = driver.window("fit");
  const auto set = [&](std::string_view content,
                       std::optional<layout::HorizontalAlignment> alignment =
                           std::nullopt) {
    gfx::Rect frame{};
    (void)ref.find("box").run([&](View& container) {
      if (alignment.has_value()) {
        text_view->set_alignment(*alignment);
      }
      text_view->set_text(content);
      frame = container.frame();
    });
    return frame;
  };

  // When
  bool wraps = true;
  (void)ref.find("box").run([&](View& container) {
    text_view->make_resizable(true, &container);
    wraps = text_view->does_word_wrap();
  });
  const gfx::Rect three = set("abc");
  const gfx::Rect six = set("abcdef");
  const gfx::Rect centered =
      set("abcdefgh", layout::HorizontalAlignment::center);
  const gfx::Rect right = set("abcdefghij", layout::HorizontalAlignment::right);
  (void)ref.find("box").run([&](View&) { text_view->make_resizable(false); });
  const gfx::Rect fixed = set("abcdefghijkl");
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_FALSE(wraps);
  EXPECT_EQ(three.x0, 50);
  EXPECT_EQ(six.x0, 50);
  EXPECT_EQ(six.width(), three.width() + 21);
  EXPECT_EQ(centered.width(), six.width() + 14);
  EXPECT_EQ(centered.x0, six.x0 - 7);
  EXPECT_EQ(right.width(), centered.width() + 14);
  EXPECT_EQ(right.x0, centered.x0 - 14);
  EXPECT_EQ(fixed, right);
}

TEST(TextViewTest, HiddenTypingKeepsThePasswordIn) {
  // What is tested: With a ManualClock: "old" typed, then hide_typing(true)
  // and msg_undo; "ab cd\n" typed; a click into the third bullet and a second
  // click there; Command+C and Command+X with all of it selected; the down
  // arrow; then hide_typing(false).
  // Success criteria: Hiding deletes the text, and undo does not bring it
  // back; the typed text is the view's text() and one line (the line break
  // a bullet too); the click hits at the bullets' widths (21 pixels in
  // FixedTextSystem, so offset 2); the double click selects all of it;
  // copying leaves the clipboard as it was, cutting the text too; the down
  // arrow goes to the very end. Shown again, the text has its two lines.
  // Why it matters: A password is typed and edited like any text, but it
  // can neither be seen nor taken out with the shortcuts (Haiku's
  // HideTyping(), specification 20.8 T5).
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningText text;
    text.type("old");

    // When / Then
    text.hide(true);
    const TextState hidden = text.ask();
    EXPECT_TRUE(hidden.hidden);
    EXPECT_EQ(hidden.text, "");
    text.send(msg_undo);
    EXPECT_EQ(text.ask().text, "");
    text.type("ab cd\n");
    const TextState typed = text.ask();
    EXPECT_EQ(typed.text, "ab cd\n");
    EXPECT_EQ(typed.lines, 1);
    clock.advance(1s);
    text.click({13 + (21 * 2) + 3, 16});
    EXPECT_EQ(text.ask().end, 2);
    text.click({13 + (21 * 2) + 3, 16});
    const TextState word = text.ask();
    EXPECT_EQ(word.start, 0);
    EXPECT_EQ(word.end, 6);
    const std::string before = clipboard_text();
    text.key("c", Modifier::command);
    text.key("x", Modifier::command);
    EXPECT_EQ(clipboard_text(), before);
    EXPECT_EQ(text.ask().text, "ab cd\n");
    text.key("\x1f");
    EXPECT_EQ(text.ask().start, 6);
    text.hide(false);
    const TextState shown = text.ask();
    EXPECT_FALSE(shown.hidden);
    EXPECT_EQ(shown.text, "ab cd\n");
    EXPECT_EQ(shown.lines, 2);
  }
  Clock::set_default(nullptr);
}

TEST(TextViewTest, InputMethodsComposeInline) {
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

TEST(TextViewTest, ADeletionWhileComposingEndsTheComposition) {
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
    (void)message.add_int32("be:selection",
                            static_cast<std::int32_t>(text.size()));
  }
  return message;
}

TEST(TextViewTest, AViewMadeReadOnlyEndsTheComposition) {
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

TEST(TextViewTest, ATextFieldLeavesEnterToAnInputMethodThatComposes) {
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

TEST(TextViewTest, NavigationKeysMoveAndSelect) {
  // What is tested: In "one two three\nfour five\nsix\n" (lines of 14,
  // 10 and 4 bytes, then an empty one): Command+End, Command+Home; End,
  // Shift+Home; Down, Shift+Down; Option+Right twice, Option+Shift+Right,
  // Option+Left twice; Command+Right, Command+Left; Option+Backspace.
  // Success criteria: Command+End and Command+Home go to the end and
  // start of the text; End stops before the line break, Shift+Home
  // selects back to the line's start; Down keeps the column on the next
  // line, Shift+Down selects a line; Option+Right goes to the end of the
  // next word, with Shift it selects it; Option+Left first collapses the
  // selection to its start, then goes to the start of the word before;
  // Command+Right and Command+Left go by words as Option does (Haiku);
  // Option+Backspace removes the word before the caret.
  // Why it matters: These are the keys of every text field and editor,
  // as Haiku binds them (its navigation shortcuts included).
  //
  // Given
  RunningText text;
  text.set_text("one two three\nfour five\nsix\n");
  // asked after each key: a key that is a shortcut of the window reaches
  // the view as a message of its own, posted behind the keys already
  // waiting (as in Haiku)
  const auto caret = [&text] {
    const TextState state = text.ask();
    return std::pair{state.start, state.end};
  };
  using Range = std::pair<std::int32_t, std::int32_t>;

  // When / Then
  text.key("\x04", Modifier::command);  // End
  EXPECT_EQ(caret(), (Range{28, 28}));
  text.key("\x01", Modifier::command);  // Home
  EXPECT_EQ(caret(), (Range{0, 0}));
  text.key("\x04");
  EXPECT_EQ(caret(), (Range{13, 13}));
  text.key("\x01", Modifier::shift);
  EXPECT_EQ(caret(), (Range{0, 13}));
  text.key("\x1d");
  text.key("\x1f");  // Down from column 13 of line 0
  EXPECT_EQ(caret(), (Range{23, 23}));
  text.key("\x1f", Modifier::shift);
  EXPECT_EQ(caret(), (Range{23, 27}));
  text.key("\x01", Modifier::command);
  EXPECT_EQ(caret(), (Range{0, 0}));
  text.key("\x1d", Modifier::option);
  EXPECT_EQ(caret(), (Range{3, 3}));
  text.key("\x1d", Modifier::option);
  EXPECT_EQ(caret(), (Range{7, 7}));
  text.key("\x1d", Modifier::option | Modifier::shift);
  EXPECT_EQ(caret(), (Range{7, 13}));
  text.key("\x1c", Modifier::option);
  EXPECT_EQ(caret(), (Range{7, 7}));
  text.key("\x1c", Modifier::option);
  EXPECT_EQ(caret(), (Range{4, 4}));
  text.key("\x1d", Modifier::command);
  EXPECT_EQ(caret(), (Range{7, 7}));
  text.key("\x1c", Modifier::command);
  EXPECT_EQ(caret(), (Range{4, 4}));
  text.key("\x08", Modifier::option);  // Backspace
  EXPECT_EQ(text.ask().text, "two three\nfour five\nsix\n");
}

TEST(TextViewTest, PageKeysGoByTheViewsHeight) {
  // What is tested: In a text of 30 lines in the view of 100 pixels
  // (lines of 14): Page Down, Page Down with Shift, Page Up; Page Down,
  // then Page Up with Shift twice.
  // Success criteria: Page Down moves the caret about a view's height
  // down (6 or 7 lines), Shift extends the selection by the same; Page Up
  // moves back up; with Shift up to the start, the selection reaches
  // from the start to where the caret was (its anchor).
  // Why it matters: Long texts are read and selected page by page.
  //
  // Given
  RunningText text;
  std::string lines;
  for (int i = 0; i < 30; i++) {
    lines += "line " + std::to_string(i) + "\n";
  }
  text.set_text(lines);
  const auto line_of = [&](std::int32_t offset) {
    return static_cast<std::int32_t>(
        std::count(lines.begin(), lines.begin() + offset, '\n'));
  };

  // When
  text.key("\x0c");  // Page Down
  const TextState down = text.ask();
  text.key("\x0c", Modifier::shift);
  const TextState selected = text.ask();
  text.key("\x0b");  // Page Up
  const TextState up = text.ask();
  text.key("\x0c");
  const TextState again = text.ask();
  text.key("\x0b", Modifier::shift);
  text.key("\x0b", Modifier::shift);
  const TextState turned = text.ask();

  // Then
  EXPECT_EQ(down.start, down.end);
  EXPECT_GE(line_of(down.start), 6);
  EXPECT_LE(line_of(down.start), 7);
  EXPECT_EQ(selected.start, down.start);
  EXPECT_EQ(line_of(selected.end) - line_of(selected.start),
            line_of(down.start));
  EXPECT_EQ(up.start, up.end);
  EXPECT_LT(up.start, selected.end);
  EXPECT_EQ(turned.start, 0);
  EXPECT_EQ(turned.end, again.start);
}

TEST(TextViewTest, SizesForTheLayout) {
  // What is tested: With the fixed text system: a text view of 200 × 100
  // (not in a window) with "aaaa bbbb cccc dddd": set_insets() and
  // insets(); set_tab_width() with "a\tb"; not editable, the height for
  // a width of 50 and of 300; min_size() and preferred_size() wrapping and
  // not wrapping; min_size() of a second view that does not wrap, with the
  // three lines "aaaa", "bb" and "ccccccc".
  // Success criteria: The insets come back and move the text rect; the
  // tab stops at the tab width; not editable it has a height for width:
  // more lines when narrower, each 14 pixels plus the insets; its
  // minimum is three lines wide and one high (with the insets), without
  // wrapping as wide as the text (NewGUI: set_word_wrap() invalidates the
  // layout; Haiku kept the old size) and as high as all of its lines: the
  // second view's is seven bytes wide and three lines high.
  // Why it matters: Text views in layouts (labels of alerts, forms) get
  // their size from these methods (Haiku's _ValidateLayoutData()).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("aaaa bbbb cccc dddd");

  // When
  view.set_insets(5, 6, 7, 8);
  float left = 0;
  float top = 0;
  float right = 0;
  float bottom = 0;
  left = view.insets().left;
  top = view.insets().top;
  right = view.insets().right;
  bottom = view.insets().bottom;
  const gfx::Rect text_rect = view.text_rect();
  view.set_text("a\tb");
  view.set_tab_width(40);
  const float tabbed = view.point_at(2).x - view.point_at(0).x;
  view.set_text("aaaa bbbb cccc dddd");
  view.make_editable(false);
  const bool height_for_width = view.has_height_for_width();
  float narrow = 0;
  float wide = 0;
  view.get_height_for_width(50, nullptr, nullptr, &narrow);
  view.get_height_for_width(300, nullptr, nullptr, &wide);
  const gfx::Size min = view.min_size();
  view.set_word_wrap(false);
  const gfx::Size unwrapped = view.min_size();
  const gfx::Size preferred = view.preferred_size();
  widgets::TextView lines({0, 0, 200, 100}, "lines", {0, 0, 200, 100});
  lines.set_insets(5, 6, 7, 8);
  lines.set_text("aaaa\nbb\nccccccc");
  lines.set_word_wrap(false);
  const gfx::Size three_lines = lines.min_size();

  // Then
  EXPECT_EQ(left, 5);
  EXPECT_EQ(top, 6);
  EXPECT_EQ(right, 7);
  EXPECT_EQ(bottom, 8);
  EXPECT_EQ(text_rect.x0, 5);
  EXPECT_EQ(text_rect.y0, 6);
  EXPECT_EQ(text_rect.x1, 200 - 7);
  EXPECT_EQ(tabbed, 40);
  EXPECT_TRUE(height_for_width);
  EXPECT_EQ(wide, 14 + 6 + 8);
  EXPECT_GT(narrow, wide);
  EXPECT_EQ(std::fmod(narrow - 14, 14), 0);
  EXPECT_EQ(min.w, (3 * 14) + 5 + 7);
  EXPECT_EQ(min.h, 14 + 6 + 8);
  EXPECT_EQ(unwrapped.w, (7 * 19) + 5 + 7);
  EXPECT_EQ(preferred.w, unwrapped.w);
  EXPECT_EQ(three_lines.w, (7 * 7) + 5 + 7);
  EXPECT_EQ(three_lines.h, (3 * 14) + 6 + 8);
  text::TextSystem::set_default(nullptr);
}

TEST(TextViewTest, TheColorSpaceIsKept) {
  // What is tested: color_space() of a new text view, then after
  // set_color_space(ColorSpace::rgba32).
  // Success criteria: rgb32 at first, then rgba32.
  // Why it matters: Ported code sets the color space of Haiku's offscreen
  // drawing; NewGUI has none, but must answer as it was set.
  //
  // Given
  widgets::TextView view({0, 0, 100, 50}, "text", {0, 0, 100, 50});
  const gfx::ColorSpace first = view.color_space();

  // When
  view.set_color_space(gfx::ColorSpace::rgba32);

  // Then
  EXPECT_EQ(first, gfx::ColorSpace::rgb32);
  EXPECT_EQ(view.color_space(), gfx::ColorSpace::rgba32);
}

TEST(TextViewTest, WhatDoesNotFitChangesNothing) {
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

TEST(TextViewTest, AssistiveTechnologyTypesUnderTheLimits) {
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

TEST(TextViewTest, ComposedTextIsTypedUnderTheLimits) {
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

TEST(TextViewTest, DisallowedCharactersAreCodePoints) {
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

TEST(TextViewTest, RangesOfCodePointsAreDisallowedAndAllowed) {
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

TEST(TextViewTest, AReversedRangeDeletesNothing) {
  // What is tested: Delete(4, 1) in "hello" with the caret at its end.
  // Success criteria: The text stays "hello", the caret at 5.
  // Why it matters: select() refuses a reversed range; erase() moved
  // the caret beyond the text with one (as Haiku's).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView view({0, 0, 200, 50}, "view", {0, 0, 200, 50});
  view.set_text("hello");
  view.select(5, 5);

  // When
  view.erase(4, 1);
  std::int32_t start = -1;
  std::int32_t end = -1;
  view.get_selection(&start, &end);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(view.text(), "hello");
  EXPECT_EQ(start, 5);
  EXPECT_EQ(end, 5);
}

TEST(TextViewTest, TheTextMayBeSetFromItself) {
  // What is tested: Text views with "A" and with "hello world":
  // set_text() with the view text() gave, and with the last five bytes of
  // it.
  // Success criteria: The first still holds "A", the second "world".
  // Why it matters: Finding 15 of the defect analysis 2026-12-19T12-40-14:
  // set_text() deleted the old text and then inserted the caller's view, which
  // pointed into it (a zero byte instead of "A"); text() is valid until the
  // text changes, so it is a valid argument of the call that changes it.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView same({0, 0, 200, 50}, "same", {0, 0, 200, 50});
  same.set_text("A");
  widgets::TextView part({0, 0, 200, 50}, "part", {0, 0, 200, 50});
  part.set_text("hello world");

  // When
  same.set_text(same.text());
  part.set_text(part.text().substr(6));
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(same.text(), "A");
  EXPECT_EQ(part.text(), "world");
}

TEST(TextViewTest, TypingIsUndoneInAViewThatCannotSelect) {
  // What is tested: A text view with "abc" and the caret at its end, made
  // not selectable (make_selectable(false)) but still editable: "xy"
  // typed, then undone.
  // Success criteria: The typing goes in at the caret ("abcxy"); undo
  // takes out what was typed, "abc" is left.
  // Why it matters: The undo record read the selection through
  // get_selection(), which gives 0, 0 in a view that cannot select (as in
  // Haiku), and undo deleted the text's first characters.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView view({0, 0, 200, 50}, "view", {0, 0, 200, 50});
  view.set_text("abc");
  view.select(3, 3);
  view.make_selectable(false);

  // When
  view.key_down("x");
  view.key_down("y");
  const std::string typed(view.text());
  view.undo(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(typed, "abcxy");
  EXPECT_EQ(view.text(), "abc");
}

TEST(TextViewTest, ADragBegunByTheTrackingStopsIt) {
  // What is tested: With a ManualClock, "two" of "one two three" selected
  // by a double click; later pressed in the selection, the text then
  // replaced by "x" under the still mouse, the clock on by 25 ms (the
  // tracking's ping); released.
  // Success criteria: The ping finds the mouse over another offset and
  // begins a drag, which ends the tracking; the view goes on answering
  // with the text "x", not scrolled.
  // Why it matters: The ping scrolled after the tracking had ended,
  // through the empty tracking state (undefined behavior; a hardened
  // standard library aborts).
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningText text;
    text.set_text("one two three");
    text.click(at(5));
    text.click(at(5));
    const TextState selected = text.ask();
    clock.advance(1s);

    // When
    text.mouse(msg_mouse_down, at(5), 1);
    text.set_text("x");
    // the press handled (its ping runner made) before the clock goes on
    (void)text.ask();
    clock.advance(25ms);
    const TextState pinged = text.ask();
    text.mouse(msg_mouse_up, at(5), 0);
    const TextState released = text.ask();

    // Then
    EXPECT_EQ(selected.start, 4);
    EXPECT_EQ(selected.end, 7);
    EXPECT_EQ(pinged.text, "x");
    EXPECT_EQ(pinged.top, 0);
    EXPECT_EQ(released.text, "x");
  }
  Clock::set_default(nullptr);
}

// A look that fills a text view's selection with red.
class SelectionLook : public test::StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "selection-color",
            .display_name = "Selection color",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<gfx::Color> text_selection_background(
      const look::Palette& /*palette*/,
      look::ControlStateFlags /*flags*/) const override {
    return gfx::Color{1, 0, 0, 1};
  }
};

TEST(TextViewTest, ALookMayFillTheSelection) {
  // What is tested: A text view with "Hello" selected, focused in an
  //   active window, recorded with the default look and with one whose
  //   text_selection_background() is red, on a white document.
  // Success criteria: The default inverts the selection (Haiku's
  //   B_OP_INVERT): it fills it ({3, 1, 38, 15}) black and draws the text
  //   over it inverted. The other look fills it red and draws the text over
  //   it in its own color, black.
  // Why it matters: macOS marks selected text with a light blue under it,
  //   the text keeping its color; Haiku's inversion made it black in the
  //   macOS look (its desktop test, 2026-12-04).
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  static const bool registered =
      look::LookRegistry::get_default()
          .add("selection-color",
               [] { return std::make_shared<const SelectionLook>(); })
          .has_value();
  (void)registered;
  const auto recorded = [&text](bool red) {
    Window window({0, 0, 300, 200}, "text");
    if (red) {
      EXPECT_TRUE(window.set_control_look("selection-color").has_value());
    }
    auto* view = dynamic_cast<widgets::TextView*>(
        window.add_child(std::make_unique<widgets::TextView>(
            gfx::Rect{10, 10, 210, 110}, "text", gfx::Rect{0, 0, 200, 100})));
    view->set_view_color(gfx::Color{1, 1, 1, 1});
    view->set_text("Hello");
    view->make_focus(true);
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    window.dispatch_message(&activated, &window);
    view->select(0, 5);
    const gfx::extension::Caps caps;
    return gfx::dump_text(*view->record_tree({.caps = caps,
                                              .palette = look::Palette::light(),
                                              .text = text,
                                              .scale = 1}));
  };

  // When
  const std::string inverted = recorded(false);
  const std::string filled = recorded(true);
  text::TextSystem::set_default(nullptr);

  // Then
  const std::string selection = "FillRect rect=[3 1 38 15] color=";
  EXPECT_NE(inverted.find(selection + "(0 0 0 1)"), std::string::npos)
      << inverted;
  EXPECT_NE(inverted.find("origin=(3 11) color=(1 1 1 1)"), std::string::npos)
      << inverted;
  EXPECT_NE(filled.find(selection + "(1 0 0 1)"), std::string::npos) << filled;
  EXPECT_EQ(filled.find(selection + "(0 0 0 1)"), std::string::npos) << filled;
  const std::size_t fill = filled.find(selection);
  EXPECT_NE(filled.find("origin=(3 11) color=(0 0 0 1)", fill),
            std::string::npos)
      << filled;
}

// The color of the first text drawn in \a dump: the "color=(...)" after its
// origin; empty if no text was drawn.
std::string drawn_text_color(const std::string& dump) {
  const std::size_t origin = dump.find("origin=(");
  if (origin == std::string::npos) {
    return {};
  }
  const std::size_t color = dump.find("color=(", origin);
  if (color == std::string::npos) {
    return {};
  }
  return dump.substr(color, dump.find(')', color) + 1 - color);
}

TEST(TextViewTest, TheTextIsDrawnInTheRoleItReports) {
  // What is tested: Under the dark palette (panel_text is 253 of 255,
  //   document_text 234), a text view with "Hello" recorded three times: with
  //   the text color role panel_text (set_text_color(look::ColorRole)); with
  //   the color that get_font_and_color() reported for that role set as a
  //   fixed text color; with the role document_text.
  // Success criteria: get_font_and_color() reports the dark palette's
  //   panel_text. The text is drawn in the same color with the role as with
  //   that color set, and in another color with document_text.
  // Why it matters: draw() ignored the role and always drew in
  //   document_text, so the screen showed another color than the view
  //   reported, in an alert (panel_text) and in a tool tip (tool_tip_text).
  //   In the light palette all three are black, which hid it.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const look::Palette previous = look::Palette::current();
  look::Palette::set_current(look::Palette::dark());
  Window window({0, 0, 300, 200}, "text");
  auto* view = dynamic_cast<widgets::TextView*>(
      window.add_child(std::make_unique<widgets::TextView>(
          gfx::Rect{10, 10, 210, 110}, "text", gfx::Rect{0, 0, 200, 100})));
  view->set_text("Hello");
  const auto recorded = [&text, view] {
    const gfx::extension::Caps caps;
    return gfx::dump_text(*view->record_tree({.caps = caps,
                                              .palette = look::Palette::dark(),
                                              .text = text,
                                              .scale = 1}));
  };

  // When
  view->set_text_color(look::ColorRole::panel_text);
  gfx::Color reported{};
  view->get_font_and_color(0, nullptr, &reported);
  const std::string by_role = drawn_text_color(recorded());
  view->set_text_color(std::optional<gfx::Color>(reported));
  const std::string by_color = drawn_text_color(recorded());
  view->set_text_color(look::ColorRole::document_text);
  const std::string by_document = drawn_text_color(recorded());
  look::Palette::set_current(previous);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(reported, look::Palette::dark().get(look::ColorRole::panel_text));
  EXPECT_NE(reported,
            look::Palette::dark().get(look::ColorRole::document_text));
  EXPECT_FALSE(by_role.empty());
  EXPECT_EQ(by_role, by_color);
  EXPECT_NE(by_role, by_document);
}

// FixedTextSystem that counts the layouts: each asks for the boundaries of
// all of the text once.
class LayoutCounter : public test::FixedTextSystem {
 public:
  std::vector<text::TextBoundaryFlags> boundaries(
      std::string_view text) const override {
    layouts++;
    return FixedTextSystem::boundaries(text);
  }

  mutable int layouts = 0;
};

TEST(TextViewTest, UndoingACutLaysTheTextOutOnce) {
  // What is tested: A stylable text view (not in a window) with "Hello
  // world", "Hello" cut to a clipboard of its own, then undone.
  // Success criteria: The undo brings "Hello world" back and lays the
  // text out once (it laid it out after inserting the text and again
  // after restoring its styles).
  // Why it matters: Finding 6 of the defect analysis of 2026-12-06: every
  // layout of a long text costs, and the undo of a paste took up to three.
  //
  // Given
  LayoutCounter text;
  text::TextSystem::set_default(&text);
  Clipboard clipboard("undo-layout");
  widgets::TextView view({0, 0, 200, 100}, "text", {0, 0, 200, 100});
  view.set_stylable(true);
  view.set_text("Hello world");
  view.select(0, 5);
  view.cut(&clipboard);

  // When
  text.layouts = 0;
  view.undo(&clipboard);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(view.text(), "Hello world");
  EXPECT_EQ(text.layouts, 1);
}

}  // namespace
