/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Sizes and parts a look decides (specification 18.13): the height of
// buttons, menu fields, text controls and tabs (ControlLook::control_height()),
// the margin of a text control (text_control_insets()), scroll bars without
// arrows (has_scroll_bar_arrows()) and the frame of a tab view's pages
// (draw_tab_content_frame()).

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

// What a SizedLook drew: the thumbs, in order, and the names of the
// methods for scroll bar buttons and the frames of groups and pages.
std::vector<gfx::Rect>& thumbs() {
  static std::vector<gfx::Rect> value;
  return value;
}
std::vector<std::string>& drawn_calls() {
  static std::vector<std::string> value;
  return value;
}

// A look that sets sizes: buttons 30 high, menu fields 26, text controls
// 24 with a margin of 5 and 4 around the text view, tabs 28; scroll bars
// without arrows. It records what it draws into thumbs and drawn_calls.
class SizedLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "sized",
            .display_name = "Sized",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<float> control_height(
      look::ControlKind kind, const text::TextSystem& /*text*/) const override {
    switch (kind) {
      case look::ControlKind::button:
        return 30.0F;
      case look::ControlKind::menu_field:
        return 26.0F;
      case look::ControlKind::text_control:
        return 24.0F;
      case look::ControlKind::tab_bar:
        return 28.0F;
      case look::ControlKind::check_box:
      case look::ControlKind::radio_button:
        break;
    }
    return std::nullopt;
  }

  look::Insets text_control_insets(
      const text::TextSystem& /*text*/) const override {
    return {.left = 5, .top = 4, .right = 5, .bottom = 4};
  }

  bool has_scroll_bar_arrows() const override { return false; }

  void draw_scroll_bar_thumb(look::DrawContext& /*unused*/, gfx::Rect& rect,
                             const gfx::Color& /*unused*/,
                             look::ControlStateFlags /*unused*/,
                             layout::Orientation /*unused*/,
                             look::KnobStyle /*unused*/) const override {
    thumbs().push_back(rect);
  }

  void draw_scroll_bar_button(
      look::DrawContext& /*unused*/, gfx::Rect /*unused*/,
      const gfx::Color& /*unused*/, const gfx::Color& /*unused*/,
      look::ControlStateFlags /*unused*/, look::ArrowDirection /*unused*/,
      layout::Orientation /*unused*/, bool /*unused*/) const override {
    drawn_calls().emplace_back("DrawScrollBarButton");
  }

  void draw_group_frame(look::DrawContext& /*unused*/, gfx::Rect& /*rect*/,
                        const gfx::Color& /*unused*/,
                        look::BorderFlags /*unused*/) const override {
    drawn_calls().emplace_back("DrawGroupFrame");
  }

  void draw_tab_content_frame(look::DrawContext& /*context*/,
                              gfx::Rect& /*rect*/, const gfx::Color& /*base*/,
                              look::BorderFlags /*borders*/) const override {
    drawn_calls().emplace_back("DrawTabContentFrame");
  }
};

// The look with the id "sized" for \a window.
void use_sized_look(Window& window) {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("sized", [] { return std::make_shared<const SizedLook>(); })
          .has_value();
  (void)registered;
  ASSERT_TRUE(window.set_control_look("sized").has_value());
}

// A menu with the item "First".
std::unique_ptr<widgets::Menu> menu() {
  auto menu = std::make_unique<widgets::Menu>("menu");
  (void)menu->add_item(std::make_unique<widgets::MenuItem>("First", nullptr));
  return menu;
}

TEST(LookMetricsTest, TheLookSetsTheHeightOfControls) {
  // What is tested: A button, a menu field, a text control and a tab view
  //   in a window whose look sets their heights (30, 26, 24 and 28) and the
  //   text control's margin (5 left and right, 4 above and below); then the
  //   tab view's own height (set_tab_height()).
  // Success criteria: Their preferred heights are the look's; the tabs are
  //   28 pixels high (tab_height() 27, Haiku's measure); the text control's
  //   text view lies 5 and 4 inside it, 16 high. A height the tab view was
  //   given wins over the look's.
  // Why it matters: macOS's controls have fixed heights (24 for buttons,
  //   22 for text fields) that Haiku's formulas from the font do not give;
  //   a look that draws a rounded text field needs room around the text
  //   view, which fills its rectangle.
  //
  // Given
  Window window({0, 0, 400, 300}, "sized");
  use_sized_look(window);
  auto* button = dynamic_cast<widgets::Button*>(window.add_child(
      std::make_unique<widgets::Button>("button", "OK", nullptr)));
  auto* field = dynamic_cast<widgets::MenuField*>(window.add_child(
      std::make_unique<widgets::MenuField>("field", "", menu())));
  auto* text_control = dynamic_cast<widgets::TextField*>(window.add_child(
      std::make_unique<widgets::TextField>("text", "", "Text", nullptr)));
  auto* tabs = dynamic_cast<widgets::TabView*>(window.add_child(
      std::make_unique<widgets::TabView>(gfx::Rect{0, 100, 300, 250}, "tabs")));
  tabs->add_tab(std::make_unique<View>("page", ViewFlag::will_draw));

  // When
  text_control->resize_to(200, text_control->preferred_size().h);
  text_control->layout(true);
  const float look_tab_height = tabs->tab_height();
  const gfx::Rect look_tab = tabs->tab_frame(0);
  tabs->set_tab_height(15);

  // Then
  EXPECT_EQ(button->preferred_size().h, 30);
  EXPECT_EQ(field->preferred_size().h, 26);
  EXPECT_EQ(text_control->preferred_size().h, 24);
  EXPECT_EQ(text_control->text_view()->frame(), (gfx::Rect{5, 4, 195, 20}));
  EXPECT_EQ(look_tab_height, 27);
  EXPECT_EQ(look_tab.height(), 28);
  EXPECT_EQ(tabs->tab_height(), 15);
}

// Where the look "focus-room" last drew a check box's and a radio
// button's box.
gfx::Rect& check_box_rect() {
  static gfx::Rect value;
  return value;
}
gfx::Rect& radio_rect() {
  static gfx::Rect value;
  return value;
}

// The look "focus-room": check boxes and radio buttons of 16, with room of 3
// around the box for the focus ring (mark_focus_insets()); it notes where it
// draws the boxes.
class FocusRoomLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "focus-room",
            .display_name = "Focus room",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<float> control_height(
      look::ControlKind kind, const text::TextSystem& /*text*/) const override {
    if (kind == look::ControlKind::check_box ||
        kind == look::ControlKind::radio_button) {
      return 16.0F;
    }
    return std::nullopt;
  }

  look::Insets mark_focus_insets(
      const text::TextSystem& /*text*/) const override {
    return {.left = 3, .top = 3, .right = 3, .bottom = 3};
  }

  void draw_check_box(look::DrawContext& /*unused*/, gfx::Rect& rect,
                      const gfx::Color& /*unused*/,
                      look::ControlStateFlags /*unused*/) const override {
    check_box_rect() = rect;
  }

  void draw_radio_button(look::DrawContext& /*unused*/, gfx::Rect& rect,
                         const gfx::Color& /*unused*/,
                         look::ControlStateFlags /*unused*/) const override {
    radio_rect() = rect;
  }
};

TEST(LookMetricsTest, TheLookKeepsRoomAroundABoxForTheFocusRing) {
  // What is tested: A check box and a radio button without labels in a
  //   window whose look makes their boxes 16 and keeps 3 around them for
  //   the focus ring (mark_focus_insets()); drawn, and their preferred sizes.
  // Success criteria: The boxes are drawn at (3, 3) to (19, 19), and the
  //   controls are 22 x 22 (Haiku's size mirrors the room to the right and
  //   bottom). (Without the room, by default, the box lies at (0, 2) as in
  //   Haiku; the other tests of check boxes keep that.)
  // Why it matters: macOS's focus ring lies 3 outside the box
  //   (docs of the macOS look); at the control's left edge it would be cut
  //   off.
  //
  // Given
  static const bool registered =
      look::LookRegistry::get_default()
          .add("focus-room",
               [] { return std::make_shared<const FocusRoomLook>(); })
          .has_value();
  (void)registered;
  Window window({0, 0, 300, 200}, "room");
  ASSERT_TRUE(window.set_control_look("focus-room").has_value());
  auto* check = dynamic_cast<widgets::CheckBox*>(window.add_child(
      std::make_unique<widgets::CheckBox>("check", "", nullptr)));
  auto* radio = dynamic_cast<widgets::RadioButton*>(window.add_child(
      std::make_unique<widgets::RadioButton>("radio", "", nullptr)));

  // When
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  (void)check->record_tree({.caps = caps,
                            .palette = look::Palette::current(),
                            .text = text,
                            .scale = 1});
  (void)radio->record_tree({.caps = caps,
                            .palette = look::Palette::current(),
                            .text = text,
                            .scale = 1});

  // Then
  EXPECT_EQ(check_box_rect(), (gfx::Rect{3, 3, 19, 19}));
  EXPECT_EQ(radio_rect(), (gfx::Rect{3, 3, 19, 19}));
  EXPECT_EQ(check->preferred_size(), (gfx::Size{22, 22}));
  EXPECT_EQ(radio->preferred_size(), (gfx::Size{22, 22}));
}

// The sized look with a slider bar of its own color, 1, 2, 3.
class BarLook : public SizedLook {
 public:
  look::LookInfo info() const override {
    return {.id = "bar",
            .display_name = "Bar",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  gfx::Color slider_bar_color(const look::Palette& /*unused*/,
                              const gfx::Color& /*unused*/) const override {
    return gfx::Color::from_rgba8(1, 2, 3, 255);
  }
};

TEST(LookMetricsTest, ASliderTakesTheBarColorOfItsWindowsLook) {
  // What is tested: A slider made outside a window, then added to a window
  //   whose look has a bar color of its own (1, 2, 3); a second slider
  //   whose bar color the application set.
  // Success criteria: The first slider's bar is the window's look's color;
  //   the second keeps the application's.
  // Why it matters: A slider asks the look for its bar color when it is
  //   made, before it has a window; a window with a look of its own (as the
  //   macOS look in a preview) would otherwise show the default look's bar.
  //
  // Given
  static const bool registered =
      look::LookRegistry::get_default()
          .add("bar", [] { return std::make_shared<const BarLook>(); })
          .has_value();
  (void)registered;
  Window window({0, 0, 300, 100}, "sliders");
  ASSERT_TRUE(window.set_control_look("bar").has_value());
  auto slider = std::make_unique<widgets::Slider>(
      "slider", "", nullptr, 0, 10, layout::Orientation::horizontal);
  auto colored = std::make_unique<widgets::Slider>(
      "colored", "", nullptr, 0, 10, layout::Orientation::horizontal);
  const gfx::Color red{1, 0, 0, 1};
  colored->set_bar_color(red);

  // When
  auto* added =
      dynamic_cast<widgets::Slider*>(window.add_child(std::move(slider)));
  auto* added_colored =
      dynamic_cast<widgets::Slider*>(window.add_child(std::move(colored)));

  // Then
  EXPECT_EQ(added->bar_color(), gfx::Color::from_rgba8(1, 2, 3, 255));
  EXPECT_EQ(added_colored->bar_color(), red);
}

TEST(LookMetricsTest, AScrollBarWithoutArrowsMovesItsThumbAlongTheWholeBar) {
  // What is tested: A horizontal scroll bar 200 x 15 from 0 to 100 with a
  //   proportion of 0.25, in a window whose look has no arrows, recorded at
  //   the values 0 and 100.
  // Success criteria: No arrow buttons are drawn; the thumb begins right
  //   after the border (x = 1) at 0 and ends right before it (x = 199) at
  //   100, a quarter of the 198 pixels long.
  // Why it matters: macOS's scroll bars have no arrows; without them the
  //   thumb may use the whole bar, and a click at the bar's end must not
  //   step as if an arrow were there.
  //
  // Given
  Window window({0, 0, 300, 100}, "bar");
  use_sized_look(window);
  auto* bar = dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{0, 0, 200, 15}, "bar", nullptr, 0.0F, 100.0F,
          layout::Orientation::horizontal)));
  bar->set_proportion(0.25F);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  const DrawEnvironment environment{
      .caps = caps, .palette = palette, .text = text, .scale = 1};
  thumbs().clear();
  drawn_calls().clear();

  // When
  bar->set_value(0);
  (void)bar->record_tree(environment);
  bar->set_value(100);
  (void)bar->record_tree(environment);

  // Then
  EXPECT_EQ(std::count(drawn_calls().begin(), drawn_calls().end(),
                       "DrawScrollBarButton"),
            0);
  ASSERT_EQ(thumbs().size(), 2U);
  EXPECT_EQ(thumbs()[0].x0, 1);
  EXPECT_EQ(thumbs()[1].x1, 199);
  EXPECT_NEAR(thumbs()[0].width(), 198 * 0.25F, 1);
}

TEST(LookMetricsTest, ATabViewsPagesHaveTheirOwnFrame) {
  // What is tested: A tab view with a fancy border (the default) in a
  //   window whose look draws the frame of a tab view's pages itself,
  //   recorded.
  // Success criteria: The look draws the pages' frame with
  //   draw_tab_content_frame(), not draw_group_frame().
  // Why it matters: macOS rounds the pages of a tab view less than a box
  //   and gives them an edge; Haiku draws both as a group frame, which stays
  //   the default (ControlLook::draw_tab_content_frame()).
  //
  // Given
  Window window({0, 0, 300, 200}, "tabs");
  use_sized_look(window);
  auto* tabs = dynamic_cast<widgets::TabView*>(window.add_child(
      std::make_unique<widgets::TabView>(gfx::Rect{0, 0, 300, 150}, "tabs")));
  tabs->add_tab(std::make_unique<View>("page", ViewFlag::will_draw));
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  drawn_calls().clear();

  // When
  (void)tabs->record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});

  // Then
  EXPECT_EQ(std::count(drawn_calls().begin(), drawn_calls().end(),
                       "DrawTabContentFrame"),
            1);
  EXPECT_EQ(
      std::count(drawn_calls().begin(), drawn_calls().end(), "DrawGroupFrame"),
      0);
}

}  // namespace
