// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The parts that share a call or a place in Haiku and that a look may draw or
// place on its own (interface version 28): the open title of a menu bar
// (specification 18.16), the surface of a tab view and the label inside a box
// (18.11), the buttons inside a spinner's field (18.14); and the controls that
// say when the mouse is over them.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/switch.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

const gfx::Color group_color = gfx::Color::from_rgba8(51, 102, 204, 255);
const gfx::Color tab_color = gfx::Color::from_rgba8(204, 102, 51, 255);
const gfx::Color title_color = gfx::Color::from_rgba8(255, 0, 255, 255);

// What PlacingLook drew.
struct Seen {
  struct Button {
    gfx::Rect rect;
    look::ControlStateFlags flags;
    look::BorderFlags borders;
  };
  int titles = 0;
  int items = 0;
  std::vector<gfx::Rect> fields;
  std::vector<Button> spinner_buttons;
  std::vector<bool> tabs_hovered;
  std::vector<look::ControlStateFlags> marks;
};
Seen& seen() {
  static Seen value;
  return value;
}

// A look that uses every hook of interface version 28 and records its calls.
class PlacingLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "placing",
            .display_name = "Placing",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<gfx::Color> group_background(
      const look::Palette& /*palette*/) const override {
    return group_color;
  }
  std::optional<gfx::Color> tab_background(
      const look::Palette& /*palette*/) const override {
    return tab_color;
  }
  std::optional<look::Insets> group_label_insets(
      const text::TextSystem& /*text*/) const override {
    return look::Insets{.left = 5, .top = 6, .right = 7, .bottom = 8};
  }

  void draw_menu_item_background(look::DrawContext& /*context*/,
                                 gfx::Rect& /*rect*/,
                                 const gfx::Color& /*base*/,
                                 look::ControlStateFlags /*flags*/,
                                 look::BorderFlags /*borders*/) const override {
    seen().items++;
  }
  void draw_menu_bar_item_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
      const gfx::Color& /*base*/,
      look::ControlStateFlags /*flags*/) const override {
    seen().titles++;
  }
  gfx::Color menu_bar_item_text_color(
      const look::Palette& /*palette*/) const override {
    return title_color;
  }

  look::Insets text_control_insets(
      const text::TextSystem& /*text*/) const override {
    return {.left = 6, .top = 5, .right = 6, .bottom = 5};
  }
  std::optional<look::Insets> spinner_button_insets(
      const text::TextSystem& /*text*/) const override {
    return look::Insets{.left = 0, .top = 1, .right = 2, .bottom = 3};
  }
  void draw_text_control_border(look::DrawContext& /*context*/, gfx::Rect& rect,
                                const gfx::Color& /*base*/,
                                look::ControlStateFlags /*flags*/,
                                look::BorderFlags /*borders*/) const override {
    seen().fields.push_back(rect);
  }
  void draw_spinner_button(look::DrawContext& /*context*/, gfx::Rect& rect,
                           const gfx::Color& /*base*/,
                           look::ControlStateFlags flags,
                           look::BorderFlags borders) const override {
    seen().spinner_buttons.push_back(
        {.rect = rect, .flags = flags, .borders = borders});
  }

  void draw_check_box(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                      const gfx::Color& /*base*/,
                      look::ControlStateFlags flags) const override {
    seen().marks.push_back(flags);
  }
  void draw_radio_button(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                         const gfx::Color& /*base*/,
                         look::ControlStateFlags flags) const override {
    seen().marks.push_back(flags);
  }
  void draw_switch(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                   const gfx::Color& /*base*/,
                   look::ControlStateFlags flags) const override {
    seen().marks.push_back(flags);
  }
  void draw_slider_thumb(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                         const gfx::Color& /*base*/,
                         look::ControlStateFlags flags,
                         layout::Orientation /*orientation*/) const override {
    seen().marks.push_back(flags);
  }
  void draw_active_tab(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                       const gfx::Color& /*base*/,
                       look::ControlStateFlags flags,
                       look::BorderFlags /*borders*/, look::Border /*side*/,
                       std::int32_t /*index*/, std::int32_t /*selected*/,
                       std::int32_t /*first*/,
                       std::int32_t /*last*/) const override {
    seen().tabs_hovered.push_back(flags.has(look::ControlState::hover));
  }
  void draw_inactive_tab(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                         const gfx::Color& /*base*/,
                         look::ControlStateFlags flags,
                         look::BorderFlags /*borders*/, look::Border /*side*/,
                         std::int32_t /*index*/, std::int32_t /*selected*/,
                         std::int32_t /*first*/,
                         std::int32_t /*last*/) const override {
    seen().tabs_hovered.push_back(flags.has(look::ControlState::hover));
  }
};

void use_placing_look(Window& window) {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("placing", [] { return std::make_shared<const PlacingLook>(); })
          .has_value();
  (void)registered;
  ASSERT_TRUE(window.set_control_look("placing").has_value());
}

// \a view recorded with the current palette, as a dump.
std::string record(View& view) {
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  return gfx::dump_text(*view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1}));
}

// The state in which \a control draws its mark, the mouse at \a where.
bool is_hovered(View& control, gfx::Point where, MouseTransit transit) {
  seen().marks.clear();
  control.mouse_moved(where, transit, nullptr);
  control.invalidate();
  (void)record(control);
  return seen().marks.size() == 1 &&
         seen().marks.front().has(look::ControlState::hover);
}

TEST(LookPlacementTest, ALabelLiesInsideTheBox) {
  // What is tested: A box of 200 x 100 at a frame, without layout support,
  //   with a check box as label view, in a look that puts labels inside with
  //   the room 5, 6, 7, 8; then with a string as its label; then the window
  //   in the application's look again.
  // Success criteria: The frame begins at the box's top; the label view lies at
  //   {5, 6} on the surface; the content begins 8 below the label. The string
  //   is drawn with its box's left top at the same place. In the other look
  //   the label view is back at {10, 0}.
  // Why it matters: GTK's frames have their label inside. A box that is not in
  //   a layout must follow the look as well.
  //
  // Given
  Window window({0, 0, 300, 200}, "label");
  use_placing_look(window);
  auto* box = dynamic_cast<widgets::GroupBox*>(window.add_child(
      std::make_unique<widgets::GroupBox>(gfx::Rect{0, 0, 200, 100}, "box")));

  // When
  (void)box->set_label(
      std::make_unique<widgets::CheckBox>("enable", "Enable", nullptr));
  View* label = box->label_view();
  const gfx::Point inside = label->frame().left_top();
  const float height = label->preferred_size().h;
  const float border = box->top_border_offset();
  const gfx::Rect content = box->inner_frame();
  const std::optional<gfx::Color> under = label->view_color();
  ASSERT_TRUE(window.set_control_look("").has_value());
  Message changed(msg_look_changed);
  box->message_received(&changed);
  const gfx::Point outside = label->frame().left_top();

  use_placing_look(window);
  box->set_label("Text");
  const std::string text = record(*box);
  const float string_height = box->inner_frame().y0 - 6 - 8;

  // Then
  EXPECT_EQ(inside, (gfx::Point{5, 6}));
  EXPECT_EQ(border, 0);
  EXPECT_EQ(content.y0, 6 + height + 8);
  EXPECT_EQ(under, group_color);
  EXPECT_EQ(outside, (gfx::Point{10, 0}));
  EXPECT_GT(string_height, 0);
  // the one text, its baseline the ascent below the label's top
  EXPECT_NE(text.find("DrawGlyphRun"), std::string::npos) << text;
  EXPECT_NE(text.find("origin=(5 "), std::string::npos) << text;
}

TEST(LookPlacementTest, ATabViewHasASurfaceOfItsOwn) {
  // What is tested: A tab view and a box, each with a group view, in a look
  //   with different colors for both; and tab_background() of a look that only
  //   fills groups.
  // Success criteria: The page lies on the tab view's color, the box's content
  //   on the box's; without a color of its own a tab view has the box's.
  // Why it matters: Yaru's boxes show the window's color, its tab pages are
  //   white; looks from before must keep one color for both.
  //
  // Given
  class GroupsOnly : public StubLook {
   public:
    std::optional<gfx::Color> group_background(
        const look::Palette& /*palette*/) const override {
      return group_color;
    }
  };
  Window window({0, 0, 300, 200}, "tabs");
  use_placing_look(window);
  auto* tabs = dynamic_cast<widgets::TabView*>(
      window.add_child(std::make_unique<widgets::TabView>("tabs")));
  tabs->add_tab(std::make_unique<layout::GroupView>("page"));
  auto* box = window.add_child(std::make_unique<widgets::GroupBox>("box"));

  // When
  const View* content =
      box->add_child(std::make_unique<layout::GroupView>("content"));

  // Then
  ASSERT_NE(window.find_view("page"), nullptr);
  EXPECT_EQ(window.find_view("page")->view_color(), tab_color);
  EXPECT_EQ(content->view_color(), group_color);
  EXPECT_EQ(GroupsOnly().tab_background(look::Palette::light()), group_color);
}

TEST(LookPlacementTest, AnOpenTitleOfAMenuBarIsNoMenuItem) {
  // What is tested: The first title of a menu bar, closed and with its menu
  //   opened by the mouse, recorded in a look that draws titles on its own;
  //   the defaults of the hooks in a look without them.
  // Success criteria: The open title gets draw_menu_bar_item_background() and
  //   the look's text color, and no draw_menu_item_background(). The defaults
  //   are the menu item's background and color.
  // Why it matters: Yaru underlines the open title and fills a menu's selected
  //   item; both came by the same call.
  //
  // Given
  Window window({0, 0, 300, 100}, "menus");
  use_placing_look(window);
  auto made =
      std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 300, 20}, "bar");
  (void)made->add_item(std::make_unique<widgets::Menu>("File"));
  auto* bar =
      dynamic_cast<widgets::MenuBar*>(window.add_child(std::move(made)));
  const StubLook plain;
  const FixedTextSystem text;
  gfx::Canvas canvas({0, 0, 100, 40});
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = palette,
                            .text = text,
                            .scale = 1};
  gfx::Rect rect{0, 0, 40, 20};
  seen() = {};

  // When
  (void)record(*bar);
  const int titles_closed = seen().titles;
  bar->mouse_down({5, 5});
  bar->invalidate();
  const std::string open = record(*bar);
  plain.draw_menu_bar_item_background(context, rect, {},
                                      look::ControlState::activated);

  // Then
  EXPECT_EQ(titles_closed, 0);
  EXPECT_EQ(seen().titles, 1);
  EXPECT_EQ(seen().items, 0);
  EXPECT_NE(open.find("color=(1 0 1 1)"), std::string::npos) << open;
  EXPECT_EQ(plain.calls(),
            (std::vector<std::string>{"DrawMenuItemBackground"}));
  EXPECT_EQ(plain.menu_bar_item_text_color(palette),
            palette.get(look::ColorRole::menu_selected_item_text));
}

TEST(LookPlacementTest, ASpinnersButtonsLieInsideItsField) {
  // What is tested: A spinner of 200 x 30 at a frame in a look that puts its
  //   buttons 1, 2 and 3 from the field's top, right and bottom edge;
  //   recorded, with the mouse over the increment button, and with the focus;
  //   then in the application's look.
  // Success criteria: The field's frame is the whole spinner; the buttons are
  //   30 wide, side by side, {138, 1, 168, 27} and {168, 1, 198, 27}, and
  //   transparent; the text view ends 6 before them. draw_spinner_button()
  //   gets the borders top and bottom, the increment right as well, hover for
  //   the button under the mouse, focused for both with the focus. In the
  //   other look they are beside the field again, with a color.
  // Why it matters: GTK has the buttons inside the field, with one focus ring
  //   around all; the button covers a part of the ring, which it must
  //   be able to draw.
  //
  // Given
  Window window({0, 0, 300, 100}, "spinner");
  use_placing_look(window);
  auto* spinner = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{0, 0, 200, 30}, "spinner", "", nullptr)));
  View* increment = spinner->find_view("increment");
  const View* decrement = spinner->find_view("decrement");
  spinner->set_divider(0);
  seen() = {};

  // When
  increment->mouse_moved({5, 5}, MouseTransit::entered, nullptr);
  (void)record(*spinner);
  const Seen drawn = seen();
  const gfx::Rect up = increment->frame();
  const gfx::Rect down = decrement->frame();
  const gfx::Rect text_frame = spinner->text_view()->frame();
  const std::optional<gfx::Color> color = increment->view_color();
  ASSERT_TRUE(window.set_control_look("").has_value());
  Message changed(msg_look_changed);
  spinner->message_received(&changed);

  // Then
  ASSERT_EQ(drawn.fields.size(), 1U);
  EXPECT_EQ(drawn.fields[0], (gfx::Rect{0, 0, 200, 30}));
  EXPECT_EQ(down, (gfx::Rect{138, 1, 168, 27}));
  EXPECT_EQ(up, (gfx::Rect{168, 1, 198, 27}));
  EXPECT_EQ(text_frame.x1, 138 - 6);
  EXPECT_FALSE(color.has_value());
  ASSERT_EQ(drawn.spinner_buttons.size(), 2U);
  for (const Seen::Button& button : drawn.spinner_buttons) {
    const bool is_increment = button.borders.has(look::Border::right);
    EXPECT_FALSE(button.borders.has(look::Border::left));
    EXPECT_TRUE(button.borders.has(look::Border::top));
    EXPECT_EQ(button.flags.has(look::ControlState::hover), is_increment);
    EXPECT_FALSE(button.flags.has(look::ControlState::focused));
  }
  EXPECT_NE(drawn.spinner_buttons[0].borders, drawn.spinner_buttons[1].borders);
  EXPECT_EQ(increment->frame().x1, 198);
  EXPECT_LT(spinner->text_view()->frame().x1, decrement->frame().x0);
  EXPECT_TRUE(increment->view_color().has_value());
}

TEST(LookPlacementTest, TheLookLearnsWhereTheMouseIs) {
  // What is tested: A check box, a radio button and a switch of 100 x 30, a
  //   slider of 200 x 40 and a tab view with two tabs; the mouse over each,
  //   then away; on the slider first beside the thumb.
  // Success criteria: Each draws its mark with ControlState::hover only while
  //   the mouse is over it, the slider only over its thumb; of the tabs only
  //   the one under the mouse.
  // Why it matters: Themes lighten what a click would reach. Only buttons,
  //   scroll bars and menu fields told the look.
  //
  // Given
  Window window({0, 0, 400, 300}, "hover");
  use_placing_look(window);
  std::vector<View*> marks;
  marks.push_back(window.add_child(
      std::make_unique<widgets::CheckBox>("check", "Check", nullptr)));
  marks.push_back(window.add_child(
      std::make_unique<widgets::RadioButton>("radio", "Radio", nullptr)));
  marks.push_back(window.add_child(
      std::make_unique<widgets::Switch>("switch", "Switch", nullptr)));
  auto* slider = dynamic_cast<widgets::Slider*>(
      window.add_child(std::make_unique<widgets::Slider>(
          "slider", "", nullptr, 0, 100, layout::Orientation::horizontal)));
  slider->resize_to(200, 40);
  const gfx::Rect thumb = slider->thumb_frame();
  auto* tabs = dynamic_cast<widgets::TabView*>(
      window.add_child(std::make_unique<widgets::TabView>("tabs")));
  tabs->add_tab(std::make_unique<View>("one", ViewFlag::will_draw));
  tabs->add_tab(std::make_unique<View>("two", ViewFlag::will_draw));
  tabs->resize_to(300, 100);

  for (View* mark : marks) {
    mark->resize_to(100, 30);

    // When
    const bool over = is_hovered(*mark, {5, 5}, MouseTransit::entered);
    const bool away = is_hovered(*mark, {500, 5}, MouseTransit::exited);

    // Then
    EXPECT_TRUE(over) << mark->name();
    EXPECT_FALSE(away) << mark->name();
  }

  // When
  const bool beside =
      is_hovered(*slider, {thumb.x1 + 20, thumb.y0 + 1}, MouseTransit::entered);
  const bool on_thumb =
      is_hovered(*slider, {thumb.x0 + 1, thumb.y0 + 1}, MouseTransit::inside);
  const gfx::Rect second = tabs->tab_frame(1);
  seen().tabs_hovered.clear();
  tabs->mouse_moved({second.x0 + 2, second.y0 + 2}, MouseTransit::entered,
                    nullptr);
  (void)record(*tabs);
  const std::vector<bool> over_second = seen().tabs_hovered;
  seen().tabs_hovered.clear();
  tabs->mouse_moved({500, 500}, MouseTransit::exited, nullptr);
  (void)record(*tabs);

  // Then
  EXPECT_FALSE(beside);
  EXPECT_TRUE(on_thumb);
  ASSERT_EQ(over_second.size(), 2U);
  EXPECT_NE(over_second[0], over_second[1]);
  EXPECT_EQ(seen().tabs_hovered, (std::vector<bool>{false, false}));
}

TEST(LookPlacementTest, HaikusLooksDoNotChangeUnderTheMouse) {
  // What is tested: draw_check_box(), draw_radio_button(), draw_switch(),
  //   draw_slider_thumb() and draw_inactive_tab() of the three built-in looks
  //   with and without ControlState::hover.
  // Success criteria: Each records the same with it as without.
  // Why it matters: Controls that did not give this state before give it now;
  //   Haiku's looks must stay as they were.
  //
  // Given
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const auto drawn = [&](const look::ControlLook& look,
                         look::ControlStateFlags flags) {
    gfx::Canvas canvas({0, 0, 300, 60});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = look::Palette::light(),
                              .text = text,
                              .scale = 1};
    const gfx::Color base =
        look::Palette::light().get(look::ColorRole::panel_background);
    gfx::Rect box{2, 2, 18, 18};
    look.draw_check_box(context, box, base, flags);
    gfx::Rect knob{22, 2, 38, 18};
    look.draw_radio_button(context, knob, base, flags);
    gfx::Rect toggle{42, 2, 90, 26};
    look.draw_switch(context, toggle, base, flags);
    gfx::Rect thumb{100, 2, 118, 20};
    look.draw_slider_thumb(context, thumb, base, flags,
                           layout::Orientation::horizontal);
    gfx::Rect tab{130, 2, 190, 26};
    look.draw_inactive_tab(context, tab, base, flags, look::all_borders,
                           look::Border::top, 1, 0, 0, 1);
    return gfx::dump_text(*canvas.finish());
  };

  for (const std::string_view id : {"haiku", "be", "flat"}) {
    const auto look = look::LookRegistry::get_default().find(id, caps);
    if (!look.has_value()) {
      continue;  // needs more than the plain capabilities
    }

    // When
    const std::string at_rest = drawn(**look, look::ControlState::is_control);
    const std::string hovered = drawn(
        **look, look::ControlState::is_control | look::ControlState::hover);

    // Then
    EXPECT_TRUE(hovered == at_rest) << id;
  }
}

}  // namespace
