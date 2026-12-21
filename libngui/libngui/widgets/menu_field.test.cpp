/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Unit tests of MenuField: the bar beside the label, choosing, clicks,
// Go() on the field's menu, and what a look changes about the label.

#include <libngui/widgets/menu_field.hpp>

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/menu_items.hpp"
#include "support/one_slot.hpp"
#include "support/recording_looper.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/menu_symbols.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using namespace ngui::test::menu;

// A pop-up menu Small, Medium, Large (21 .. 23), Medium marked.
std::unique_ptr<widgets::PopUpMenu> size_menu() {
  auto menu = std::make_unique<widgets::PopUpMenu>("size");
  menu->add_item(item("Small", 21));
  menu->add_item(item("Medium", 22));
  menu->add_item(item("Large", 23));
  menu->item_at(1)->set_marked(true);
  return menu;
}

TEST(MenuFieldTest, TheBarShowsTheMarkedItemBesideTheLabel) {
  // What is tested: A menu field for a layout, "Size:" with a pop-up menu
  // whose "Medium" is marked, laid out at its minimum size; one at a
  // frame of 200 × 24 with a fixed-size bar; one with a plain menu (not
  // radio) whose first item is disabled and second a separator; the
  // first field disabled.
  // Success criteria: The bar's item shows the marked label, or the first
  // enabled item that is not a separator. The bar begins two pixels right
  // of the divider, which is the label width plus the label spacing; the
  // field is two pixels larger than the bar on each side and as wide as
  // wanted. At a frame the divider is half the width (Haiku's 99) and the
  // fixed bar reaches to two pixels before the right edge. The field's
  // bar does not become the window's key menu bar. Disabling the field
  // disables its bar.
  // Why it matters: The menu field is Haiku's choice control; its
  // geometry must match Haiku's for the look to fit.
  //
  // Given
  Window window({0, 0, 300, 200}, "fields");
  auto* field = dynamic_cast<widgets::MenuField*>(window.add_child(
      std::make_unique<widgets::MenuField>("size", "Size:", size_menu())));
  auto* framed = dynamic_cast<widgets::MenuField*>(
      window.add_child(std::make_unique<widgets::MenuField>(
          gfx::Rect{0, 100, 200, 124}, "framed", "Label", size_menu(), true)));
  auto plain = std::make_unique<widgets::Menu>("plain");
  plain->add_item(item("Off", 31));
  plain->item_at(0)->set_enabled(false);
  plain->add_separator_item();
  plain->add_item(item("On", 32));
  auto* first = dynamic_cast<widgets::MenuField*>(
      window.add_child(std::make_unique<widgets::MenuField>("plain", "Plain",
                                                            std::move(plain))));

  // When
  const gfx::Size min = field->min_size();
  field->resize_to(min.w, min.h);
  field->layout(true);
  const gfx::Rect bar = field->menu_bar()->frame();
  const gfx::Size bar_min = field->menu_bar()->min_size();
  const float divider =
      std::ceil(text::TextSystem::get_default().string_width(
          "Size:", text::FontRole::plain)) +
      field->look().default_label_spacing(text::TextSystem::get_default());
  field->set_enabled(false);

  // Then
  EXPECT_EQ(field->menu_item()->label(), "Medium");
  EXPECT_EQ(first->menu_item()->label(), "On");
  EXPECT_EQ(window.key_menu_bar(), nullptr);
  EXPECT_EQ(field->divider(), divider);
  EXPECT_EQ(bar.x0, divider + 2);
  EXPECT_EQ(bar.y0, 2);
  EXPECT_EQ(min.w, bar_min.w + divider + 4);
  EXPECT_EQ(min.h, bar_min.h + 4);
  EXPECT_EQ(field->max_size().w, layout::size_unlimited);
  EXPECT_EQ(framed->divider(), 99);
  EXPECT_EQ(framed->menu_bar()->frame().x0, 101);
  EXPECT_EQ(framed->menu_bar()->frame().x1, 198);
  EXPECT_FALSE(field->is_enabled());
  EXPECT_FALSE(field->menu_bar()->is_enabled());
}

constexpr std::uint32_t disable_field = four_char_code("DSFD");
constexpr std::uint32_t go_field_menu = four_char_code("GOFM");

// A window with a menu field "Size:" at (10, 100), 200 wide, a fixed bar,
// with size_menu(); the field has the focus. It records the messages
// 21 .. 23 and answers msg_ask with the field's label, whether it tracks, the
// open popups and the last one's frame, the bar item's frame and the menu
// items' frames on the screen while open, and the focus view's name. On
// go_field_menu it opens the field's menu with go() at the message's
// "where" (auto invoke) and records the labels go() reports done ("-" for
// none); it answers whether the bar's item is selected and the menu tracks
// after go().
class FieldWindow : public Window {
 public:
  FieldWindow() : Window({0, 0, 400, 300}, "field") {
    field_ = dynamic_cast<widgets::MenuField*>(
        add_child(std::make_unique<widgets::MenuField>(
            gfx::Rect{10, 100, 210, 124}, "field", "Size:", size_menu(),
            true)));
    field_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what >= 21 && message->what <= 23) {
      chosen_.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == disable_field) {
      field_->set_enabled(false);
      return;
    }
    if (message->what == go_field_menu) {
      auto* menu = dynamic_cast<widgets::PopUpMenu*>(field_->menu());
      const gfx::Point where = message->get_point("where", {0, 0});
      if (menu == nullptr ||
          !menu->go(where, {.auto_invoke = true},
                    [this](widgets::MenuItem* item) {
                      done_.push_back(item != nullptr ? item->label() : "-");
                    })
               .has_value()) {
        done_.emplace_back("Go() failed");
      }
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_string("label", field_->menu_item()->label());
    (void)reply.add_bool("tracking", field_->menu_bar()->is_tracking());
    (void)reply.add_bool("barSelected", SelectedItem::of(field_->menu_item()));
    auto* pop_up = dynamic_cast<widgets::PopUpMenu*>(field_->menu());
    (void)reply.add_bool("goTracking",
                         pop_up != nullptr && pop_up->is_tracking());
    for (const std::string& done : done_) {
      (void)reply.add_string("done", done);
    }
    (void)reply.add_int32("popups", count_popups());
    if (count_popups() > 0) {
      (void)reply.add_rect("last", popup_at(count_popups() - 1)->frame());
    }
    const gfx::Rect item = field_->menu_item()->frame();
    const gfx::Point item_origin =
        field_->menu_bar()->convert_to_screen({item.x0, item.y0});
    (void)reply.add_rect(
        "item", {item_origin.x, item_origin.y, item_origin.x + item.width(),
                 item_origin.y + item.height()});
    const gfx::Rect bar = field_->menu_bar()->bounds();
    const gfx::Point bar_origin =
        field_->menu_bar()->convert_to_screen({bar.x0, bar.y0});
    (void)reply.add_rect(
        "bar", {bar_origin.x, bar_origin.y, bar_origin.x + bar.width(),
                bar_origin.y + bar.height()});
    // whether the field fills its label in menu_selected_background: in
    // its own list, the first one drawn, before its bar's
    const gfx::extension::Caps caps;
    const look::Palette palette = look::Palette::current();
    gfx::Canvas probe({0, 0, 1, 1});
    probe.fill_rect(
        {0, 0, 1, 1},
        {.color = palette.get(look::ColorRole::menu_selected_background)});
    const std::string probe_dump = gfx::dump_text(*probe.finish());
    const std::size_t color_at = probe_dump.find("color=");
    const std::string color = probe_dump.substr(
        color_at, probe_dump.find(')', color_at) - color_at + 1);
    const std::string tree = gfx::dump_text(
        *field_->record_tree({.caps = caps,
                              .palette = palette,
                              .text = text::TextSystem::get_default(),
                              .scale = 1}));
    const std::size_t own = tree.find("DrawList offset=");
    const std::string field =
        tree.substr(own, tree.find("DrawList offset=", own + 1) - own);
    bool label_highlighted = false;
    for (std::size_t at = 0; at < field.size();) {
      const std::size_t end = std::min(field.find('\n', at), field.size());
      const std::string line = field.substr(at, end - at);
      if (line.starts_with("  FillRect rect=[0 ") &&
          line.find(color) != std::string::npos) {
        label_highlighted = true;
      }
      at = end + 1;
    }
    (void)reply.add_bool("labelHighlighted", label_highlighted);
    widgets::Menu* menu = field_->menu();
    for (std::int32_t i = 0; i < menu->count_items(); i++) {
      const gfx::Rect frame = menu->item_at(i)->frame();
      const gfx::Point origin =
          menu->window() != nullptr
              ? menu->convert_to_screen({frame.x0, frame.y0})
              : gfx::Point{0, 0};
      (void)reply.add_rect("items",
                           {origin.x, origin.y, origin.x + frame.width(),
                            origin.y + frame.height()});
    }
    for (const std::int32_t chosen : chosen_) {
      (void)reply.add_int32("chosen", chosen);
    }
    (void)reply.add_string(
        "focus", current_focus() != nullptr ? current_focus()->name() : "");
    (void)message->send_reply(reply);
  }

 private:
  widgets::MenuField* field_ = nullptr;
  std::vector<std::int32_t> chosen_;
  std::vector<std::string> done_;
};

// The state a FieldWindow answers.
struct FieldState {
  std::string label;
  bool tracking = false;
  std::int32_t popups = -1;
  gfx::Rect last{};
  gfx::Rect item{};
  gfx::Rect bar{};
  std::vector<gfx::Rect> items;
  std::vector<std::int32_t> chosen;
  std::string focus;
  bool bar_selected = false;
  bool go_tracking = false;
  bool label_highlighted = false;
  std::vector<std::string> done;
};

class RunningField {
 public:
  RunningField() : window_(*Looper::run(std::make_unique<FieldWindow>())) {}

  ~RunningField() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
  }
  RunningField(const RunningField&) = delete;
  RunningField& operator=(const RunningField&) = delete;
  RunningField(RunningField&&) = delete;
  RunningField& operator=(RunningField&&) = delete;

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void click(gfx::Point where) {
    mouse(msg_mouse_down, where, 1);
    mouse(msg_mouse_up, where, 0);
  }

  void key(char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void send(std::uint32_t what) {
    EXPECT_TRUE(window_.send_message(Message(what)).has_value());
  }

  void go_menu(gfx::Point where) {
    Message message(go_field_menu);
    (void)message.add_point("where", where);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  FieldState ask() {
    // Twice, as RunningMenus::ask().
    Message reply;
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    FieldState state;
    state.label = reply.get_string("label", "?");
    state.tracking = reply.get_bool("tracking", false);
    state.popups = reply.get_int32("popups", -1);
    state.last = reply.get_rect("last", {});
    state.item = reply.get_rect("item", {});
    state.bar = reply.get_rect("bar", {});
    state.label_highlighted = reply.get_bool("labelHighlighted", false);
    for (std::int32_t i = 0; auto item = reply.find_rect("items", i); i++) {
      state.items.push_back(*item);
    }
    for (std::int32_t i = 0; auto chosen = reply.find_int32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    state.focus = reply.get_string("focus", "?");
    state.bar_selected = reply.get_bool("barSelected", true);
    state.go_tracking = reply.get_bool("goTracking", false);
    for (std::int32_t i = 0; auto done = reply.find_string("done", i); i++) {
      state.done.emplace_back(*done);
    }
    return state;
  }

 private:
  Messenger window_;
};

gfx::Point center(const gfx::Rect& rect) {
  return {(rect.x0 + rect.x1) / 2, (rect.y0 + rect.y1) / 2};
}

TEST(MenuFieldTest, ChoosingAnItemChangesTheLabel) {
  // What is tested: A click on the bar of a menu field showing "Medium",
  // then a click on "Large" in the opened menu; Down, Up, Up and Enter
  // while the field has the focus; the field disabled and clicked.
  // Success criteria: The click opens the pop-up menu so that "Medium"
  // lies exactly over the bar's item, moved 8 pixels left as in Haiku
  // (for the check mark), and keeps it open (the release is in the
  // field). Choosing "Large" sends its message (23), closes the
  // menu and shows "Large". Down opens the menu without a selection; Up
  // selects the last item, then "Medium"; Enter chooses it (22), and the
  // field has the focus again. A disabled field does not open.
  // Why it matters: The menu field is how a user picks one of several
  // options, with the mouse or the keyboard.
  //
  // Given
  RunningField field;
  const FieldState before = field.ask();

  // When
  field.click(center(before.item));
  const FieldState opened = field.ask();
  ASSERT_EQ(opened.items.size(), 3U);
  field.click(center(opened.items[2]));
  const FieldState chosen = field.ask();
  field.key(keys::down_arrow);
  const FieldState key_opened = field.ask();
  field.key(keys::up_arrow);
  field.key(keys::up_arrow);
  field.key(keys::enter);
  const FieldState key_chosen = field.ask();
  field.send(disable_field);
  field.click(center(before.item));
  const FieldState disabled = field.ask();

  // Then
  EXPECT_EQ(before.label, "Medium");
  EXPECT_TRUE(opened.tracking);
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(opened.items[1].y0, before.item.y0);
  EXPECT_EQ(opened.items[1].x0, before.item.x0 - 8);
  EXPECT_EQ(opened.last.y0, opened.items[0].y0 - 1);
  EXPECT_FALSE(chosen.tracking);
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_EQ(chosen.label, "Large");
  EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{23}));
  EXPECT_TRUE(key_opened.tracking);
  EXPECT_EQ(key_opened.popups, 1);
  EXPECT_EQ(key_opened.focus, "_mc_mb_");
  EXPECT_EQ(key_chosen.label, "Medium");
  EXPECT_EQ(key_chosen.chosen, (std::vector<std::int32_t>{23, 22}));
  EXPECT_EQ(key_chosen.focus, "field");
  EXPECT_FALSE(disabled.tracking);
  EXPECT_EQ(disabled.popups, 0);
}

TEST(MenuFieldTest, AClickAnywhereOnTheBarOpensTheMenu) {
  // What is tested: A click on the bar of a menu field showing "Medium",
  // 4 pixels before the bar's right end, far beside the item's label.
  // Success criteria: The menu opens and stays open, as with a click on
  // the label.
  // Why it matters: The bar is one button; a look draws it over its
  // whole width (macOS's popup button). The tracker took the item under
  // the mouse instead of the bar's only item: it decided in MenuBar's
  // constructor whether the bar was a menu field's, before it was one,
  // so a click beside the label did nothing (the macOS look's desktop
  // test, 2026-12-04).
  //
  // Given
  RunningField field;
  const FieldState before = field.ask();
  ASSERT_GT(before.bar.x1 - 4, before.item.x1 + 20);

  // When
  field.click({before.bar.x1 - 4, (before.bar.y0 + before.bar.y1) / 2});
  const FieldState opened = field.ask();

  // Then
  EXPECT_TRUE(opened.tracking);
  EXPECT_EQ(opened.popups, 1);
}

TEST(MenuItemLookTest, AWiderMarginKeepsTheFieldsLabelInPlace) {
  // What is tested: A click on a menu field's bar, the field made while
  // the current look's item margin is 30 on the left, wider than Haiku's
  // with the same label spacing.
  // Success criteria: The pop-up opens 8 left of the bar's item and by
  // what 30 exceeds Haiku's margin with the look's spacing, so that
  // "Medium" in it starts where it does on the bar.
  // Why it matters: The menu field lines its label up with the open
  // menu's (Haiku: 8 for its check mark column); a wider column must not
  // shift the text.
  //
  // Given
  register_margin_look();
  const test::ScopedLook look("menu-margins");
  RunningField field;
  const FieldState before = field.ask();
  const MarginLook margins;
  const float haiku =
      margins
          .look::ControlLook::menu_item_margins(text::TextSystem::get_default())
          .left;

  // When
  field.click(center(before.item));
  const FieldState opened = field.ask();

  // Then
  ASSERT_EQ(opened.items.size(), 3U);
  EXPECT_EQ(opened.items[1].x0, before.item.x0 - 8 - (30 - haiku));
}

// A look that leaves a menu field's label unhighlighted while its menu is
// open.
class PlainLabelLook : public test::StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "plain-label",
            .display_name = "Plain label",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  bool highlights_menu_field_label() const override { return false; }
};

TEST(MenuFieldTest, ALookMayLeaveTheLabelUnhighlighted) {
  // What is tested: A click on the bar of a menu field opening its menu,
  //   with the default look and with one whose highlights_menu_field_label()
  //   is false; the field recorded while the menu is open.
  // Success criteria: With the default the label is filled with
  //   menu_selected_background (BeOS R5, Haiku); with the other look it is
  //   not, and the menu is open all the same.
  // Why it matters: macOS does not highlight a popup button's label; the
  //   macOS look's menu field showed it blue while its menu was open (its
  //   desktop test, 2026-12-04).
  //
  // Given
  static const bool registered =
      look::LookRegistry::get_default()
          .add("plain-label",
               [] { return std::make_shared<const PlainLabelLook>(); })
          .has_value();
  (void)registered;
  const auto opened = [] {
    RunningField field;
    const FieldState before = field.ask();
    field.click(center(before.item));
    return field.ask();
  };

  // When
  const FieldState highlighted = opened();
  FieldState plain;
  {
    const test::ScopedLook look("plain-label");
    plain = opened();
  }

  // Then
  EXPECT_TRUE(highlighted.tracking);
  EXPECT_TRUE(highlighted.label_highlighted);
  EXPECT_TRUE(plain.tracking);
  EXPECT_FALSE(plain.label_highlighted);
}

TEST(MenuFieldTest, GoOnTheFieldsMenuStaysInThatMenu) {
  // What is tested: With a ManualClock: window code opens the menu of a
  // menu field showing "Medium" with go() at (250, 150), away from the
  // field (auto invoke); the clock is advanced past the click time; the
  // mouse is moved over the field's bar, pressed and released there.
  // The menu is opened again the same way, the mouse moved over the bar,
  // then onto "Large" and clicked.
  // Success criteria: go() opens the menu without the field's bar
  // tracking. With the mouse over the bar the menu stays open and the
  // bar's item is not selected; released over the bar, the menu closes
  // with nothing chosen ("-"), not with the bar's item. The second time
  // "Large" is chosen (23) and reported done, the field shows "Large",
  // and the bar's item is not selected afterwards.
  // Why it matters: go() on a menu that has a supermenu (here the field's
  // bar) is supported: the tracking must stay in the menu go() opened.
  // Climbing into the bar selected its item, left it selected after the
  // menu closed and could report the bar's item as the choice (open
  // question Q11 of the defect analysis of 2026-11-30).
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningField field;
    const FieldState before = field.ask();

    // When
    field.go_menu({250, 150});
    const FieldState opened = field.ask();
    clock.advance(1s);
    field.mouse(msg_mouse_moved, center(before.item), 0);
    const FieldState over_bar = field.ask();
    field.mouse(msg_mouse_down, center(before.item), 1);
    field.mouse(msg_mouse_up, center(before.item), 0);
    const FieldState released_over_bar = field.ask();
    field.go_menu({250, 150});
    const FieldState reopened = field.ask();
    ASSERT_EQ(reopened.items.size(), 3U);
    clock.advance(1s);
    field.mouse(msg_mouse_moved, center(before.item), 0);
    field.mouse(msg_mouse_moved, center(reopened.items[2]), 0);
    field.click(center(reopened.items[2]));
    const FieldState chosen = field.ask();

    // Then
    EXPECT_EQ(before.label, "Medium");
    EXPECT_TRUE(opened.go_tracking);
    EXPECT_FALSE(opened.tracking);
    EXPECT_EQ(opened.popups, 1);
    EXPECT_TRUE(over_bar.go_tracking);
    EXPECT_EQ(over_bar.popups, 1);
    EXPECT_FALSE(over_bar.bar_selected);
    EXPECT_FALSE(released_over_bar.go_tracking);
    EXPECT_EQ(released_over_bar.popups, 0);
    EXPECT_FALSE(released_over_bar.bar_selected);
    EXPECT_EQ(released_over_bar.label, "Medium");
    EXPECT_TRUE(released_over_bar.chosen.empty());
    EXPECT_EQ(released_over_bar.done, (std::vector<std::string>{"-"}));
    EXPECT_TRUE(reopened.go_tracking);
    EXPECT_FALSE(chosen.go_tracking);
    EXPECT_FALSE(chosen.tracking);
    EXPECT_EQ(chosen.popups, 0);
    EXPECT_FALSE(chosen.bar_selected);
    EXPECT_EQ(chosen.label, "Large");
    EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{23}));
    EXPECT_EQ(chosen.done, (std::vector<std::string>{"-", "Large"}));
  }
  Clock::set_default(nullptr);
}

}  // namespace
