/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The surface of groups (specification 18.11): a look that fills boxes and
// the content of tab views (ControlLook::group_background()) gives the views
// in them its color as their panel background, and a box puts its label
// above the surface.

#include <cstddef>
#include <memory>
#include <optional>
#include <string>

#include <gtest/gtest.h>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/window.hpp>

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

// the surface of SurfaceLook; in eight bits, as a palette keeps it
const gfx::Color surface = gfx::Color::from_rgba8(51, 102, 204, 255);

// A look that fills groups: the stub (frame insets 1, 2, 3, 4), with the
// surface surface.
class SurfaceLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "surface",
            .display_name = "Surface",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<gfx::Color> group_background(
      const look::Palette& /*palette*/) const override {
    return surface;
  }
};

// \a window in SurfaceLook.
void use_surface_look(Window& window) {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("surface", [] { return std::make_shared<const SurfaceLook>(); })
          .has_value();
  (void)registered;
  ASSERT_TRUE(window.set_control_look("surface").has_value());
}

// How often \a what occurs in \a text.
int count(const std::string& text, const std::string& what) {
  int count = 0;
  for (std::size_t at = text.find(what); at != std::string::npos;
       at = text.find(what, at + 1)) {
    count++;
  }
  return count;
}

// A box with a check box as label view around a group view with a check box
// and a view of a fixed color, 200 × 100 in \a window, laid out.
struct BoxInWindow {
  explicit BoxInWindow(Window& window) {
    box = dynamic_cast<widgets::GroupBox*>(
        window.add_child(std::make_unique<widgets::GroupBox>("box")));
    (void)box->set_label(
        std::make_unique<widgets::CheckBox>("enable", "Enable", nullptr));
    group = box->add_child(std::make_unique<layout::GroupView>("group"));
    option = group->add_child(
        std::make_unique<widgets::CheckBox>("option", "Option", nullptr));
    fixed =
        group->add_child(std::make_unique<View>("fixed", ViewFlag::will_draw));
    box->resize_to(200, 100);
    box->layout(true);
  }

  widgets::GroupBox* box = nullptr;
  View* group = nullptr;
  View* option = nullptr;
  View* fixed = nullptr;
};

TEST(GroupSurfaceTest, TheViewsInABoxLieOnItsSurface) {
  // What is tested: A fancy box in a window with a look that fills groups
  // (surface): a check box as its label view, a group view in it with a
  // check box and a plain view of the default white; their view colors,
  // the box's top border and inner frame, what the box records, and the
  // group view recorded alone (View::record()).
  // Success criteria: The group view and the check box in it have the
  // surface as their view color, and the box records it twice, as their
  // backgrounds; the group view alone is recorded on it, three times with
  // the background of the picture; the label view and the box keep the window's
  // panel background, the plain view its white. The top border is the whole
  // label's height down (the label above the surface), and the inner
  // frame is the look's group frame insets (1, 2, 3, 4) in from the
  // surface: (1, label + 2, 197, 96).
  // Why it matters: macOS fills a box and puts its title above it. Views
  // that fill their panel background, as the controls and the layout views
  // do, would otherwise lie as rectangles of the window's color on it.
  //
  // Given
  Window window({0, 0, 300, 200}, "surface");
  use_surface_look(window);
  const BoxInWindow in(window);
  const gfx::Color panel =
      look::Palette::current().get(look::ColorRole::panel_background);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  const DrawEnvironment environment{
      .caps = caps, .palette = palette, .text = text, .scale = 1};

  // When
  const std::string recorded =
      gfx::dump_text(*in.box->record_tree(environment));
  const auto exported = in.group->record();

  // Then
  const float label_height = in.box->label_view()->preferred_size().h;
  EXPECT_EQ(in.group->view_color(), surface);
  EXPECT_EQ(in.option->view_color(), surface);
  EXPECT_EQ(in.box->label_view()->view_color(), panel);
  EXPECT_EQ(in.box->view_color(), panel);
  EXPECT_EQ(in.fixed->view_color(), (gfx::Color{1, 1, 1, 1}));
  EXPECT_EQ(count(recorded, "color=(0.2 0.4 0.8 1)"), 2) << recorded;
  ASSERT_TRUE(exported.has_value()) << exported.error().message;
  EXPECT_EQ(count(gfx::dump_text(**exported), "color=(0.2 0.4 0.8 1)"), 3)
      << gfx::dump_text(**exported);
  EXPECT_EQ(in.box->top_border_offset(), label_height);
  EXPECT_EQ(in.box->inner_frame(), (gfx::Rect{1, label_height + 2, 197, 96}));
}

TEST(GroupSurfaceTest, HaikusLooksKeepTheirBoxes) {
  // What is tested: The box of the test above in a window with the
  // application's look, which does not fill groups.
  // Success criteria: Every view in the box keeps its own view color (the
  // panel background, the plain view white); the top border is half the
  // label down, as Haiku counts it ((height - 1) / 2), and the inner frame
  // is Haiku's, 3 in and below the label.
  // Why it matters: Haiku's three looks draw a box as a frame around the
  // views on the window's background; nothing may change for them.
  //
  // Given
  Window window({0, 0, 300, 200}, "no surface");
  ASSERT_FALSE(
      window.look().group_background(look::Palette::current()).has_value());

  // When
  const BoxInWindow in(window);

  // Then
  const gfx::Color panel =
      look::Palette::current().get(look::ColorRole::panel_background);
  const float label_height = in.box->label_view()->preferred_size().h;
  EXPECT_EQ(in.group->view_color(), panel);
  EXPECT_EQ(in.option->view_color(), panel);
  EXPECT_EQ(in.fixed->view_color(), (gfx::Color{1, 1, 1, 1}));
  EXPECT_EQ(in.box->top_border_offset(), (label_height - 1) / 2);
  EXPECT_EQ(in.box->inner_frame(), (gfx::Rect{3, label_height, 197, 97}));
}

TEST(GroupSurfaceTest, TheTabsViewsLieOnTheSurfaceOfAFancyBorder) {
  // What is tested: A tab view with one tab, a group view, in a window
  // with a look that fills groups; recorded, then given a plain border.
  // Success criteria: With the fancy border (the default) the container
  // view and the page have the surface as their view color; the plain
  // border gives them the window's panel background again and drops what
  // they recorded, so that they draw anew.
  // Why it matters: macOS fills the content of a tab view as it fills a
  // box; only the border the look draws as a group has a surface.
  //
  // Given
  Window window({0, 0, 300, 200}, "tabs");
  use_surface_look(window);
  auto* tabs = dynamic_cast<widgets::TabView*>(
      window.add_child(std::make_unique<widgets::TabView>("tabs")));
  tabs->add_tab(std::make_unique<layout::GroupView>("page"));
  View* page = window.find_view("page");
  ASSERT_NE(page, nullptr);
  tabs->resize_to(200, 100);
  tabs->layout(true);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  const DrawEnvironment environment{
      .caps = caps, .palette = palette, .text = text, .scale = 1};
  (void)tabs->record_tree(environment);
  const bool recorded = page->is_valid();
  const gfx::Color on_fancy = page->view_color().value_or(gfx::Color{});
  const gfx::Color container_on_fancy =
      tabs->container_view()->view_color().value_or(gfx::Color{});

  // When
  tabs->set_border(BorderStyle::plain);

  // Then
  const gfx::Color panel = palette.get(look::ColorRole::panel_background);
  EXPECT_TRUE(recorded);
  EXPECT_EQ(on_fancy, surface);
  EXPECT_EQ(container_on_fancy, surface);
  EXPECT_FALSE(page->is_valid());
  EXPECT_EQ(page->view_color(), panel);
  EXPECT_EQ(tabs->container_view()->view_color(), panel);
}

}  // namespace
