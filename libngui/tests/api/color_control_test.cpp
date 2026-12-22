/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_picked = four_char_code("PICK");
constexpr std::uint32_t msg_modified = four_char_code("MODI");
constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_palette = four_char_code("PALT");
constexpr std::uint32_t msg_disable = four_char_code("DISA");

// The packed value of red, green and blue.
constexpr std::int32_t packed_color(std::uint32_t red, std::uint32_t green,
                                    std::uint32_t blue) {
  return static_cast<std::int32_t>((red << 24) | (green << 16) | (blue << 8));
}

// A window with the color control "color" (32 × 8 cells of 8 pixels) at
// (10, 10), focused, sending msg_picked and as modification message
// msg_modified to the window, which counts them; msg_ask is answered with
// the value, the three texts and the counts;
// msg_palette switches the palette mode, msg_disable disables the control.
class ColorWindow : public Window {
 public:
  ColorWindow() : Window({0, 0, 500, 200}, "color") {
    control_ = dynamic_cast<widgets::ColorControl*>(
        add_child(std::make_unique<widgets::ColorControl>(
            gfx::Point{10, 10}, widgets::ColorControlLayout::cells32x8, 8.0F,
            "color", std::make_unique<Message>(msg_picked))));
    control_->set_modification_message(std::make_unique<Message>(msg_modified));
    control_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what == msg_picked) {
      picked_++;
      return;
    }
    if (message->what == msg_modified) {
      modified_++;
      return;
    }
    if (message->what == msg_palette) {
      control_->set_palette_mode(message->get_bool("on", true));
      return;
    }
    if (message->what == msg_disable) {
      control_->set_enabled(false);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_int32("value", control_->value());
    for (const char* name : {"_red", "_green", "_blue"}) {
      (void)reply.add_string(
          "texts",
          dynamic_cast<widgets::TextField*>(control_->find_view(name))->text());
    }
    (void)reply.add_int32("picked", picked_);
    (void)reply.add_int32("modified", modified_);
    (void)message->send_reply(reply);
  }

 private:
  widgets::ColorControl* control_ = nullptr;
  std::int32_t picked_ = 0;
  std::int32_t modified_ = 0;
};

struct ColorState {
  std::int32_t value = -1;
  std::vector<std::string> texts;
  std::int32_t picked = -1;
  std::int32_t modified = -1;
};

// A running ColorWindow, activated, with the fixed text system.
class RunningColor {
 public:
  RunningColor() {
    text::TextSystem::set_default(&text_);
    window_ = *Looper::run(std::make_unique<ColorWindow>());
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    EXPECT_TRUE(window_.send_message(activated).has_value());
  }

  ~RunningColor() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    text::TextSystem::set_default(nullptr);
  }
  RunningColor(const RunningColor&) = delete;
  RunningColor& operator=(const RunningColor&) = delete;
  RunningColor(RunningColor&&) = delete;
  RunningColor& operator=(RunningColor&&) = delete;

  void send(const Message& message) {
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void key(std::string_view bytes, std::int32_t repeats = 0) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    (void)message.add_int32("be:key_repeat", repeats);
    send(message);
  }

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    send(message);
  }

  ColorState ask() {
    Message reply;
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    ColorState state{.value = reply.get_int32("value", -1),
                     .texts = {},
                     .picked = reply.get_int32("picked", -1),
                     .modified = reply.get_int32("modified", -1)};
    for (std::int32_t i = 0; auto text = reply.find_string("texts", i); i++) {
      state.texts.emplace_back(*text);
    }
    return state;
  }

 private:
  FixedTextSystem text_;
  Messenger window_;
};

// In the window: the control's palette frame begins at (12, 12) and is
// 257 wide; each ramp is 16 high: gray from y 12, red from 28, green from
// 44, blue from 60.
constexpr float left = 12;

TEST(ColorControlTest, TheValueIsThePackedColor) {
  // What is tested: A color control outside a window: the color (200,
  // 100, 50) set as a gfx::Color, then the packed value of (1, 2, 3).
  // Success criteria: The value is red << 24 | green << 16 | blue << 8;
  // color() gives the color back; the three text fields show the
  // components; a low byte set in the value is cleared, as ColorWell does
  // (API consistency analysis 2026-12-16T15-02-14, finding 72).
  // Why it matters: Haiku's BColorControl keeps the color in its int32
  // value; applications read it either way.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColorControl control({0, 0}, widgets::ColorControlLayout::cells32x8,
                                8.0F, "color");

  // When
  control.set_color(gfx::Color::from_rgba8(200, 100, 50));
  const std::int32_t packed = control.value();
  const gfx::Color as_color = control.color();
  control.set_value(packed_color(1, 2, 3));
  std::vector<std::string> texts;
  for (const char* name : {"_red", "_green", "_blue"}) {
    texts.emplace_back(
        dynamic_cast<widgets::TextField*>(control.find_view(name))->text());
  }
  control.set_value(packed_color(4, 5, 6) | 0x7F);
  const std::int32_t masked = control.value();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(masked, packed_color(4, 5, 6));
  EXPECT_EQ(packed, packed_color(200, 100, 50));
  EXPECT_EQ(as_color, gfx::Color::from_rgba8(200, 100, 50));
  EXPECT_EQ(texts, (std::vector<std::string>{"1", "2", "3"}));
}

TEST(ColorControlTest, ALayoutAndFlagsCanBeGiven) {
  // What is tested: A color control for a layout of 32 × 8 cells of 8
  // pixels, beside one at (0, 0) made as before; one at (0, 0) following
  // all sides, without ViewFlag::navigable; the defaults.
  // Success criteria: The layout's control prefers the size of the other;
  // the given resizing mode and flags are taken; by default it follows
  // left and top and is navigable.
  // Why it matters: ColorControl had neither a layout constructor nor
  // flags, which every other control has (API consistency analysis
  // 2026-12-16T15-02-14, finding 82).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColorControl framed({0, 0}, widgets::ColorControlLayout::cells32x8,
                               8.0F, "framed");
  widgets::ColorControl layouted("layouted",
                                 widgets::ColorControlLayout::cells32x8, 8.0F);
  const widgets::ColorControl following(
      {0, 0}, widgets::ColorControlLayout::cells32x8, 8.0F, "following",
      nullptr, follow_all, ViewFlag::will_draw);

  // When
  const gfx::Size framed_size = framed.preferred_size();
  const gfx::Size layouted_size = layouted.preferred_size();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(layouted_size, framed_size);
  EXPECT_EQ(following.resizing_mode(), follow_all);
  EXPECT_FALSE(following.flags().has(ViewFlag::navigable));
  EXPECT_EQ(framed.resizing_mode(), follow_left_top);
  EXPECT_TRUE(framed.flags().has(ViewFlag::navigable));
  EXPECT_TRUE(layouted.flags().has(ViewFlag::navigable));
}

TEST(ColorControlTest, CellsAndFieldsMakeItsSize) {
  // What is tested: With the fixed text system (plain font 12 points), a
  // control of 32 × 8 cells of 8 pixels; then 16 × 16 cells; cells of 2
  // pixels; the palette mode.
  // Success criteria: The ramps' frame (2 pixels of bevel around it) is
  // 257 × 64 from (2, 2), so the control's frame is 261 wide plus 6 and
  // the red field's width, the fields beside it; 16 × 16 cells make it
  // 129 + 4 wide and 128 + 4 high; cells are at least 6 pixels; in
  // palette mode the frame is a pixel higher (the grid's last line).
  // Why it matters: Haiku's _LayoutView() and GetPreferredSize(), in
  // pixel counts.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColorControl control({0, 0}, widgets::ColorControlLayout::cells32x8,
                                8.0F, "color");
  const View* red = control.find_view("_red");

  // When
  const gfx::Rect bounds = control.bounds();
  const gfx::Rect red_frame = red->frame();
  const float field_width = red->bounds().width();
  control.set_layout(widgets::ColorControlLayout::cells16x16);
  const gfx::Rect square = control.bounds();
  control.set_cell_size(2);
  const float minimum = control.cell_size();
  control.set_cell_size(8);
  control.set_layout(widgets::ColorControlLayout::cells32x8);
  control.set_palette_mode(true);
  const gfx::Rect palette = control.bounds();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(bounds.width(), 261 - 1 + 6 + field_width);
  EXPECT_EQ(red_frame.x0, 266);
  EXPECT_GE(bounds.height(), 68);
  EXPECT_EQ(square.width(), 133 - 1 + 6 + field_width);
  EXPECT_EQ(square.height(), 132);
  EXPECT_EQ(minimum, 6);
  EXPECT_EQ(control.layout(), widgets::ColorControlLayout::cells32x8);
  EXPECT_EQ(palette.height(), std::max(69.0F, bounds.height()));
}

TEST(ColorControlTest, ACellSizeHasAnUpperLimitAndNotANumberKeepsIt) {
  // What is tested: With the fixed text system (plain font 12 points), a
  // control of 32 × 8 cells of 8 pixels: set_cell_size() with NaN, with
  // infinity and with 10; a control made with cells of NaN.
  // Success criteria: NaN keeps the cells of 8. Infinity gives the
  // largest cells, 1024, and a finite preferred size; 10 gives 10. The
  // control made with NaN has the smallest cells, 6.
  // Why it matters: The cell size had no upper limit: infinity made the
  // control prefer an infinite size, which a layout hands on to the
  // window (ADR-138: a size is clamped, NaN keeps the old value).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColorControl control({0, 0}, widgets::ColorControlLayout::cells32x8,
                                8.0F, "color");
  const widgets::ColorControl made(
      {0, 0}, widgets::ColorControlLayout::cells32x8,
      std::numeric_limits<float>::quiet_NaN(), "made");

  // When
  control.set_cell_size(std::numeric_limits<float>::quiet_NaN());
  const float after_nan = control.cell_size();
  control.set_cell_size(std::numeric_limits<float>::infinity());
  const float largest = control.cell_size();
  const gfx::Size preferred = control.preferred_size();
  control.set_cell_size(10);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(after_nan, 8);
  EXPECT_EQ(largest, 1024);
  EXPECT_TRUE(std::isfinite(preferred.w) && std::isfinite(preferred.h));
  EXPECT_EQ(control.cell_size(), 10);
  EXPECT_EQ(made.cell_size(), 6);
}

TEST(ColorControlTest, ALayoutOutsideTheEnumerationIsRefused) {
  // What is tested: A control of 32 × 8 cells given a layout that is no
  // enumerator (0 and 5 columns, by a cast); a control made with 0
  // columns.
  // Success criteria: In a release build set_layout() is ignored and the
  // control keeps its 32 × 8 cells; the control made with 0 columns has
  // 32 × 8 cells. In a debug build each asserts.
  // Why it matters: The number of rows is 256 divided by the columns: 0
  // columns divided by zero, and any other number was stored (ADR-138: an
  // enumerator outside its enumeration is a programming error, asserted
  // and ignored).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColorControl control({0, 0}, widgets::ColorControlLayout::cells32x8,
                                8.0F, "color");
  // NOLINTBEGIN(clang-analyzer-optin.core.EnumCastOutOfRange): on purpose
  const auto none = static_cast<widgets::ColorControlLayout>(0);
  const auto five = static_cast<widgets::ColorControlLayout>(5);
  // NOLINTEND(clang-analyzer-optin.core.EnumCastOutOfRange)

  // When / Then
#ifdef NDEBUG
  control.set_layout(none);
  control.set_layout(five);
  EXPECT_EQ(control.layout(), widgets::ColorControlLayout::cells32x8);
  const widgets::ColorControl made({0, 0}, none, 8.0F, "made");
  EXPECT_EQ(made.layout(), widgets::ColorControlLayout::cells32x8);
#else
  EXPECT_DEATH(control.set_layout(none), "layout outside");
  EXPECT_DEATH(control.set_layout(five), "layout outside");
  EXPECT_DEATH(widgets::ColorControl({0, 0}, none, 8.0F, "made"),
               "layout outside");
#endif
  text::TextSystem::set_default(nullptr);
}

TEST(ColorControlTest, TheMouseSetsAComponent) {
  // What is tested: In a running window, the control at (10, 10) with 32
  // × 8 cells of 8 pixels at black: a press in the middle of the red ramp
  // (128 pixels in), dragged to its left end and beyond; a press on the
  // gray ramp at its right end; a move without a press.
  // Success criteria: The press sets red to 127 ((128 × 255) / 256), the
  // drag to 0 also beyond the ramp; the gray ramp sets all three to 255.
  // Each press and move that changes the value sends the modification
  // message (2, then 3); the release invokes only if the press and drag
  // changed the value: not after the drag back to black, once after the
  // gray press. A move without a press sends nothing.
  // Why it matters: Haiku's ramps: a click or drag on a ramp picks that
  // component. ADR-140: the modification message during the interaction,
  // the message at its end (Haiku invoked on every press and move).
  //
  // Given
  RunningColor control;

  // When
  control.mouse(msg_mouse_down, {left + 128, 36}, 1);
  const ColorState pressed = control.ask();
  control.mouse(msg_mouse_moved, {left, 36}, 1);
  control.mouse(msg_mouse_moved, {left - 20, 36}, 1);
  const ColorState dragged = control.ask();
  control.mouse(msg_mouse_up, {left - 20, 36}, 0);
  const ColorState released = control.ask();
  control.mouse(msg_mouse_down, {left + 256, 20}, 1);
  control.mouse(msg_mouse_up, {left + 256, 20}, 0);
  const ColorState gray = control.ask();
  control.mouse(msg_mouse_moved, {left + 10, 36}, 0);
  const ColorState hovered = control.ask();

  // Then
  EXPECT_EQ(pressed.value, packed_color(127, 0, 0));
  EXPECT_EQ(pressed.texts.at(0), "127");
  EXPECT_EQ(dragged.value, packed_color(0, 0, 0));
  EXPECT_EQ(gray.value, packed_color(255, 255, 255));
  EXPECT_EQ(hovered.value, gray.value);
  EXPECT_EQ(hovered.picked, gray.picked);
  EXPECT_EQ(hovered.modified, gray.modified);
  EXPECT_EQ(released.modified, 2);
  EXPECT_EQ(released.picked, 0);
  EXPECT_EQ(gray.modified, 3);
  EXPECT_EQ(gray.picked, 1);
}

TEST(ColorControlTest, KeysStepTheFocusedRamp) {
  // What is tested: The focused control at black: Right; Down and Right
  // twice; Up twice and Left; Right with the key repeating 5 times; Space.
  // Success criteria: The focus starts on red: Right makes red 1. Down
  // moves to green, which Right raises to 2. Up twice wraps around to
  // blue, Left keeps it at 0. A repeating key steps by 5 (blue 5). Space
  // changes nothing (NewGUI: Control's toggle is not passed on).
  // Why it matters: Haiku's keyboard use of the ramps.
  //
  // Given
  RunningColor control;

  // When
  control.key(std::string(1, keys::right_arrow));
  const ColorState red = control.ask();
  control.key(std::string(1, keys::down_arrow));
  control.key(std::string(1, keys::right_arrow));
  control.key(std::string(1, keys::right_arrow));
  const ColorState green = control.ask();
  control.key(std::string(1, keys::up_arrow));
  control.key(std::string(1, keys::up_arrow));
  control.key(std::string(1, keys::left_arrow));
  const ColorState stays = control.ask();
  control.key(std::string(1, keys::right_arrow), 5);
  const ColorState faster = control.ask();
  control.key(" ");
  const ColorState space = control.ask();

  // Then
  EXPECT_EQ(red.value, packed_color(1, 0, 0));
  EXPECT_EQ(green.value, packed_color(1, 2, 0));
  EXPECT_EQ(stays.value, packed_color(1, 2, 0));
  EXPECT_EQ(faster.value, packed_color(1, 2, 5));
  EXPECT_EQ(space.value, faster.value);
}

TEST(ColorControlTest, ADisabledControlIgnoresKeys) {
  // What is tested: The focused control at black: Right; then, disabled
  // while it has the focus, Right, Down and Right again.
  // Success criteria: The first Right makes red 1 and sends the message.
  // Disabled, the keys change nothing: the value stays, the focus stays on
  // the red ramp and no message is sent.
  // Why it matters: A disabled control takes no input. The mouse, a drop
  // and assistive technology were refused, but the keys still changed
  // the color and sent the message.
  //
  // Given
  RunningColor control;

  // When
  control.key(std::string(1, keys::right_arrow));
  const ColorState enabled = control.ask();
  control.send(Message(msg_disable));
  control.key(std::string(1, keys::right_arrow));
  control.key(std::string(1, keys::down_arrow));
  control.key(std::string(1, keys::right_arrow));
  const ColorState disabled = control.ask();

  // Then
  EXPECT_EQ(enabled.value, packed_color(1, 0, 0));
  EXPECT_EQ(enabled.picked, 1);
  EXPECT_EQ(disabled.value, packed_color(1, 0, 0));
  EXPECT_EQ(disabled.picked, 1);
}

TEST(ColorControlTest, TheFieldsTakeNumbers) {
  // What is tested: The text fields of a control outside a window: "200"
  // in the green field and "999" in the blue one, then the fields'
  // message.
  // Success criteria: The color is (0, 200, 255): a number over 255 is
  // 255; the field shows "255" afterwards.
  // Why it matters: Haiku's text fields for the components: Enter in one
  // sets the color from all three.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColorControl control({0, 0}, widgets::ColorControlLayout::cells32x8,
                                8.0F, "color");
  auto* green = dynamic_cast<widgets::TextField*>(control.find_view("_green"));
  auto* blue = dynamic_cast<widgets::TextField*>(control.find_view("_blue"));

  // When
  green->set_text("200");
  blue->set_text("999");
  Message entered(*green->message());
  control.message_received(&entered);
  const std::int32_t value = control.value();
  const std::string blue_text(blue->text());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(value, packed_color(0, 200, 255));
  EXPECT_EQ(blue_text, "255");
}

TEST(ColorControlTest, TheFieldsTakeDigitsOnly) {
  // What is tested: The red field of a control, emptied, with these keys
  // typed into its text view: "1", "x", U+00E9, U+20AC, "2".
  // Success criteria: The field shows "12".
  // Why it matters: The fields disallowed the values 0 to 255 without the
  // digits. Since the text view compares code points, that left every
  // character from U+0100 on, such as the euro sign; the fields now
  // disallow all code points but the digits.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const widgets::ColorControl control(
      {0, 0}, widgets::ColorControlLayout::cells32x8, 8.0F, "color");
  auto* red = dynamic_cast<widgets::TextField*>(control.find_view("_red"));
  red->set_text("");

  // When
  for (const std::string& key :
       {std::string("1"), std::string("x"), std::string("\xC3\xA9"),
        std::string("\xE2\x82\xAC"), std::string("2")}) {
    red->text_view()->key_down(key);
  }
  const std::string red_text(red->text());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(red_text, "12");
}

TEST(ColorControlTest, ThePaletteShowsHaikusSystemColors) {
  // What is tested: SystemPalette for black, pure red, white and (100,
  // 150, 200); a control in palette mode in a running window: a click on
  // the cell in column 3 of row 1 (index 35); the right arrow; back to
  // the ramps.
  // Success criteria: Black is index 0, red 42, white 31 (Haiku's index
  // map reduces it to 248 gray first), (100, 150, 200) a palette color
  // near it. The click picks index 35's color (0, 0, 179) and invokes
  // once; in palette mode the arrows do nothing; the ramps keep the
  // color.
  // Why it matters: The NewGUI option shows Haiku's 256-color palette as
  // Haiku does on an 8-bit screen.
  //
  // Given
  RunningColor control;
  Message on(msg_palette);
  (void)on.add_bool("on", true);
  Message off(msg_palette);
  (void)off.add_bool("on", false);

  // When
  const std::uint8_t black =
      widgets::SystemPalette::index_for_color({0, 0, 0, 1});
  const std::uint8_t red = widgets::SystemPalette::index_for_color(
      gfx::Color::from_rgba8(255, 0, 0));
  const std::uint8_t white = widgets::SystemPalette::index_for_color(
      gfx::Color::from_rgba8(255, 255, 255));
  const gfx::Color nearest = widgets::SystemPalette::color_for_index(
      widgets::SystemPalette::index_for_color(
          gfx::Color::from_rgba8(100, 150, 200)));
  control.send(on);
  control.mouse(msg_mouse_down, {left + (3 * 8) + 4, left + 8 + 4}, 1);
  control.mouse(msg_mouse_up, {left + (3 * 8) + 4, left + 8 + 4}, 0);
  const ColorState clicked = control.ask();
  control.key(std::string(1, keys::right_arrow));
  const ColorState keys = control.ask();
  control.send(off);
  const ColorState ramps = control.ask();

  // Then
  EXPECT_EQ(black, 0);
  EXPECT_EQ(red, 42);
  EXPECT_EQ(white, 31);
  EXPECT_LT(std::abs(nearest.r - (100.0F / 255)), 0.1F);
  EXPECT_LT(std::abs(nearest.b - (200.0F / 255)), 0.1F);
  EXPECT_EQ(clicked.value, packed_color(0, 0, 179));
  EXPECT_EQ(clicked.texts, (std::vector<std::string>{"0", "0", "179"}));
  EXPECT_EQ(clicked.picked, 1);
  EXPECT_EQ(keys.value, clicked.value);
  EXPECT_EQ(ramps.texts, (std::vector<std::string>{"0", "0", "179"}));
}

TEST(ColorControlTest, ThePalettesRightBorderIsTheLastColumn) {
  // What is tested: A control in palette mode in a running window (its
  // palette frame 257 wide from x 12: 32 cells of 8 and the border
  // pixel): clicks on the border pixel x 268 in row 1, on the last cell
  // of row 1 (index 63) and on the first cell of row 2 (index 64).
  // Success criteria: The border pixel picks the color of index 63, not
  // that of index 64.
  // Why it matters: The cell under the pointer is picked; the border
  // pixel counted as column 32, which is the next row's first cell.
  //
  // Given
  RunningColor control;
  Message on(msg_palette);
  (void)on.add_bool("on", true);
  control.send(on);
  const auto click = [&control](gfx::Point where) {
    control.mouse(msg_mouse_down, where, 1);
    control.mouse(msg_mouse_up, where, 0);
    return control.ask();
  };

  // When
  const ColorState border = click({left + (32 * 8), left + 8 + 4});
  const ColorState last_cell = click({left + (31 * 8) + 4, left + 8 + 4});
  const ColorState next_row = click({left + 4, left + (2 * 8) + 4});

  // Then
  EXPECT_EQ(border.value, last_cell.value);
  EXPECT_NE(last_cell.value, next_row.value);
}

TEST(ColorControlTest, AssistiveTechnologyReadsAndSetsIt) {
  // What is tested: A color control outside a window at (40, 80, 120):
  // the accessible info; set_value "#102030", then "red"; disabled,
  // SetValue again.
  // Success criteria: Role color_well, value "#285078", with set_value and
  // Focus; "#102030" sets it, "red" is invalid_argument; disabled, SetValue
  // is not_supported.
  // Why it matters: Screen readers read and set the color as "#rrggbb"
  // (AccessKit's color well).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColorControl control({0, 0}, widgets::ColorControlLayout::cells32x8,
                                8.0F, "color");
  control.set_color(gfx::Color::from_rgba8(40, 80, 120));

  // When
  accessibility::AccessibleInfo info;
  control.get_accessible_info(&info);
  Message hex;
  (void)hex.add_string("value", "#102030");
  const auto set = control.perform_accessible_action(
      accessibility::AccessibleAction::set_value, hex);
  const std::int32_t after_set = control.value();
  Message word;
  (void)word.add_string("value", "red");
  const auto bad = control.perform_accessible_action(
      accessibility::AccessibleAction::set_value, word);
  control.set_enabled(false);
  const auto disabled = control.perform_accessible_action(
      accessibility::AccessibleAction::set_value, hex);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(info.role, accessibility::AccessibleRole::color_well);
  EXPECT_EQ(info.value, "#285078");
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::set_value));
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::focus));
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(after_set, packed_color(0x10, 0x20, 0x30));
  ASSERT_FALSE(bad.has_value());
  EXPECT_EQ(bad.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(disabled.error().code, ErrorCode::not_supported);
}

// A view "swatch" that drags a message with the color (40, 80, 120).
class Swatch : public View {
 public:
  Swatch()
      : View(gfx::Rect{300, 150, 340, 190}, "swatch", follow_left_top,
             ViewFlag::will_draw) {}

  void mouse_down(gfx::Point /* where*/) override {
    Message message(four_char_code("SWAT"));
    (void)message.add_color("color", gfx::Color::from_rgba8(40, 80, 120));
    drag_message(message, bounds());
  }
};

// The color control's value, read on its window's thread.
std::int32_t value_of(WindowRef& window) {
  std::int32_t value = -1;
  (void)window.find("color").run([&value](View& view) {
    value = dynamic_cast<widgets::ColorControl&>(view).value();
  });
  return value;
}

TEST(ColorControlTest, ADroppedColorSetsIt) {
  // What is tested: In a running window, a view dragging a message with a
  // color field onto the color control's ramps; then onto it disabled.
  // Success criteria: The first drop sets (40, 80, 120); disabled, a drop
  // changes nothing.
  // Why it matters: Haiku takes colors dropped from other views and
  // applications (a field of the color type).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-color-drop-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 600, 300}, "Colors",
                                        WindowLook::titled);
  (void)owned->add_child(std::make_unique<widgets::ColorControl>(
      gfx::Point{10, 10}, widgets::ColorControlLayout::cells32x8, 8.0F,
      "color"));
  (void)owned->add_child(std::make_unique<Swatch>());
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Colors");

  // When
  ASSERT_TRUE(driver.drag(ref, {320, 170}, {100, 40}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::int32_t dropped = value_of(ref);
  (void)ref.find("color").run([](View& view) {
    dynamic_cast<widgets::ColorControl&>(view).set_value(packed_color(1, 2, 3));
    dynamic_cast<widgets::ColorControl&>(view).set_enabled(false);
  });
  ASSERT_TRUE(driver.advance(1s).has_value());
  ASSERT_TRUE(driver.drag(ref, {320, 170}, {100, 40}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::int32_t disabled = value_of(ref);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(dropped, packed_color(40, 80, 120));
  EXPECT_EQ(disabled, packed_color(1, 2, 3));
}

TEST(ColorControlTest, KeysWrapAndStepFasterDownToo) {
  // What is tested: The focused control at black: Down three times, Right
  //   twice with the key repeating 5 times, Left repeating, then Left.
  // Success criteria: Down past blue wraps to red; the repeating Right
  //   steps red by 5 to 10, the repeating Left back by 5 to 5, the plain
  //   Left by 1 to 4.
  // Why it matters: Haiku's ramps step faster while a key repeats, in both
  //   directions.
  //
  // Given
  RunningColor control;

  // When
  for (int i = 0; i < 3; i++) {
    control.key(std::string(1, keys::down_arrow));
  }
  control.key(std::string(1, keys::right_arrow), 5);
  control.key(std::string(1, keys::right_arrow), 5);
  const ColorState faster = control.ask();
  control.key(std::string(1, keys::left_arrow), 5);
  const ColorState back = control.ask();
  control.key(std::string(1, keys::left_arrow));
  const ColorState one_less = control.ask();

  // Then
  EXPECT_EQ(faster.value, packed_color(10, 0, 0));
  EXPECT_EQ(back.value, packed_color(5, 0, 0));
  EXPECT_EQ(one_less.value, packed_color(4, 0, 0));
}

TEST(ColorControlTest, TheMouseOnEveryRampAndThePalette) {
  // What is tested: A control outside a window (ramps from (2, 2), 257
  //   wide, 16 high each: gray, red, green, blue) at black: disabled and
  //   pressed on the red ramp; pressed outside the ramps; pressed halfway
  //   on the green ramp, on the blue ramp; pressed on the gray ramp and
  //   dragged to its left end. In palette mode (set twice): pressed on the
  //   first cell, dragged to the 32nd, dragged out of the palette. A move
  //   without a press.
  // Success criteria: Disabled or outside nothing changes. Halfway sets
  //   green, then blue, to 127; the gray ramp sets all three, to 0 at its
  //   left end. In the palette the press picks black and the drag the
  //   lightest gray of the first row (index 31, 248); outside the palette the
  //   drag changes nothing.
  // Why it matters: Haiku's BColorControl tracks the mouse on the ramp it
  //   was pressed on and over the palette.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColorControl control({0, 0}, widgets::ColorControlLayout::cells32x8,
                                8.0F, "color");
  const float middle = 2 + 128;

  // When
  control.set_enabled(false);
  control.mouse_down({middle, 25});
  const std::int32_t disabled = control.value();
  control.set_enabled(true);
  control.mouse_down({500, 500});
  const std::int32_t outside = control.value();
  control.mouse_down({middle, 40});
  control.mouse_up({middle, 40});
  const std::int32_t green = control.value();
  control.mouse_down({middle, 55});
  control.mouse_up({middle, 55});
  const std::int32_t blue = control.value();
  control.mouse_down({middle, 5});
  const std::int32_t gray = control.value();
  control.mouse_moved({2, 5}, MouseTransit::inside, nullptr);
  control.mouse_up({2, 5});
  const std::int32_t gray_left = control.value();
  control.set_palette_mode(true);
  control.set_palette_mode(true);
  const bool palette = control.is_palette_mode();
  control.mouse_down({6, 6});
  const std::int32_t first_cell = control.value();
  control.mouse_moved({2 + (31 * 8) + 4, 6}, MouseTransit::inside, nullptr);
  const std::int32_t last_cell = control.value();
  control.mouse_moved({600, 6}, MouseTransit::outside, nullptr);
  const std::int32_t out_of_palette = control.value();
  control.mouse_up({600, 6});
  control.mouse_moved({6, 6}, MouseTransit::inside, nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(disabled, 0);
  EXPECT_EQ(outside, 0);
  EXPECT_EQ(green, packed_color(0, 127, 0));
  EXPECT_EQ(blue, packed_color(0, 127, 127));
  EXPECT_EQ(gray, packed_color(127, 127, 127));
  EXPECT_EQ(gray_left, 0);
  EXPECT_TRUE(palette);
  EXPECT_EQ(first_cell, 0);
  EXPECT_EQ(last_cell, packed_color(248, 248, 248));
  EXPECT_EQ(out_of_palette, last_cell);
  EXPECT_EQ(control.value(), last_cell);
}

TEST(ColorControlTest, AssistiveTechnologyFocusesAndRefusesBadDigits) {
  // What is tested: A color control outside a window: its accessible info
  //   into nothing; the actions focus and click; set_value "#zz0000".
  // Success criteria: Focus is the control's own and succeeds; click is
  //   Control's, a space, which changes nothing; "#zz0000" is
  //   invalid_argument. The color stays.
  // Why it matters: Screen readers may send any text; only "#rrggbb" with
  //   hexadecimal digits sets the color.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColorControl control({0, 0}, widgets::ColorControlLayout::cells32x8,
                                8.0F, "color");
  control.set_color(gfx::Color::from_rgba8(40, 80, 120));
  Message letters;
  (void)letters.add_string("value", "#zz0000");

  // When
  control.get_accessible_info(nullptr);
  const auto focus = control.perform_accessible_action(
      accessibility::AccessibleAction::focus, Message());
  const auto click = control.perform_accessible_action(
      accessibility::AccessibleAction::click, Message());
  const auto bad = control.perform_accessible_action(
      accessibility::AccessibleAction::set_value, letters);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(focus.has_value());
  EXPECT_TRUE(click.has_value());
  EXPECT_EQ(bad.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(control.value(), packed_color(40, 80, 120));
}

}  // namespace
