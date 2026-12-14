/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The tab bar a look asks for (specification 18.12): Haiku's, the tabs at
// the start of their side above the box, or centered with the box running
// through their middle (ControlLook::tab_bar()); the label of the selected
// tab drawn activated.

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/widgets/tab_view.hpp>

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

// What the looks below were asked to draw, in order.
struct Seen {
  std::vector<std::string> order;  // "box" and "tab"
  gfx::Rect box{};
  look::BorderFlags borders;
  std::vector<std::pair<std::string, look::ControlStateFlags>> labels;
};
Seen& seen() {
  static Seen value;
  return value;
}

// The stub look, recording the box, the tabs and the labels of a tab view
// into seen; Haiku's tab bar.
class RecordingLook : public StubLook {
 public:
  using StubLook::draw_label;

  look::LookInfo info() const override {
    return {.id = "recording tabs",
            .display_name = "Recording tabs",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  void draw_group_frame(look::DrawContext& /*unused*/, gfx::Rect& rect,
                        const gfx::Color& /*unused*/,
                        look::BorderFlags borders) const override {
    seen().order.emplace_back("box");
    seen().box = rect;
    seen().borders = borders;
  }

  void draw_active_tab(look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
                       const gfx::Color& /*unused*/,
                       look::ControlStateFlags /*unused*/,
                       look::BorderFlags /*unused*/, look::Border /*unused*/,
                       std::int32_t /*unused*/, std::int32_t /*unused*/,
                       std::int32_t /*unused*/,
                       std::int32_t /*unused*/) const override {
    seen().order.emplace_back("tab");
  }

  void draw_inactive_tab(look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
                         const gfx::Color& /*unused*/,
                         look::ControlStateFlags /*unused*/,
                         look::BorderFlags /*unused*/, look::Border /*unused*/,
                         std::int32_t /*unused*/, std::int32_t /*unused*/,
                         std::int32_t /*unused*/,
                         std::int32_t /*unused*/) const override {
    seen().order.emplace_back("tab");
  }

  void draw_label(look::DrawContext& /*unused*/, std::string_view label,
                  gfx::Rect /*unused*/, const gfx::Color& /*unused*/,
                  look::ControlStateFlags flags,
                  const layout::Alignment& /*unused*/,
                  const gfx::Color* /*unused*/) const override {
    seen().labels.emplace_back(std::string(label), flags);
  }
};

// The recording look with the tabs centered and the box through them.
class CenteredLook : public RecordingLook {
 public:
  look::LookInfo info() const override {
    return {.id = "centered tabs",
            .display_name = "Centered tabs",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  look::TabBarLayout tab_bar() const override {
    return {.centered = true, .over_content = true};
  }
};

// A tab view of 300 × 150 with the tabs "One", "Two" and "Three", the
// second selected, in \a window drawn by the look \a id, recorded.
widgets::TabView* recorded_tabs(Window& window, std::string_view id) {
  static const bool registered =
      look::LookRegistry::get_default().add(
          "recording tabs",
          [] { return std::make_shared<const RecordingLook>(); }) &&
      look::LookRegistry::get_default().add("centered tabs", [] {
        return std::make_shared<const CenteredLook>();
      });
  (void)registered;
  EXPECT_TRUE(window.set_control_look(id).has_value());
  auto* tabs = dynamic_cast<widgets::TabView*>(window.add_child(
      std::make_unique<widgets::TabView>(gfx::Rect{0, 0, 300, 150}, "tabs")));
  for (const char* label : {"One", "Two", "Three"}) {
    auto tab = std::make_unique<widgets::Tab>();
    tab->set_label(label);
    tabs->add_tab(std::make_unique<View>(label, ViewFlag::will_draw),
                  std::move(tab));
  }
  tabs->select(1);

  seen() = {};
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  (void)tabs->record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
  return tabs;
}

// The flags the label \a label was drawn with.
look::ControlStateFlags label_flags(std::string_view label) {
  for (const auto& [drawn, flags] : seen().labels) {
    if (drawn == label) {
      return flags;
    }
  }
  ADD_FAILURE() << "no label " << label;
  return {};
}

TEST(TabBarTest, HaikusTabsStartAboveTheBox) {
  // What is tested: A tab view of 300 × 150 with three tabs, the second
  //   selected, in a look with Haiku's tab bar (the default of tab_bar()),
  //   recorded.
  // Success criteria: The first tab begins after the window spacing; the
  //   tabs are drawn before the box, which begins below them without its
  //   top border; the label of the selected tab is drawn activated, the
  //   others not, none as a control.
  // Why it matters: Haiku's looks keep their tab views; the activated label
  //   is new for every look, and Haiku's draw labels without
  //   ControlState::is_control as before.
  //
  // Given
  Window window({0, 0, 320, 200}, "tabs");

  // When
  const widgets::TabView* tabs = recorded_tabs(window, "recording tabs");

  // Then
  EXPECT_EQ(tabs->tab_frame(0).x0,
            layout::LayoutUtils::compose_spacing(layout::use_window_spacing));
  EXPECT_EQ(seen().order,
            (std::vector<std::string>{"tab", "tab", "tab", "box"}));
  EXPECT_EQ(seen().box.y0, tabs->tab_height());
  EXPECT_EQ(seen().borders,
            look::all_borders & ~look::BorderFlags(look::Border::top));
  EXPECT_TRUE(label_flags("Two").has(look::ControlState::activated));
  EXPECT_FALSE(label_flags("One").has(look::ControlState::activated));
  EXPECT_FALSE(label_flags("Three").has(look::ControlState::activated));
  EXPECT_FALSE(label_flags("Two").has(look::ControlState::is_control));
}

TEST(TabBarTest, ALookCanCenterTheTabsOverTheBox) {
  // What is tested: The tab view of the test above in a look that centers
  //   the tabs and runs the box through them (tab_bar()).
  // Success criteria: The three tabs, each as wide as the first, lie in the
  //   middle of the 300 points: the first begins at
  //   floor((300 - 3 × width) / 2). The box is drawn first, closed on every
  //   side, from the middle of the tabs (floor(tab height / 2)); the tabs
  //   over it. The selected label is activated.
  // Why it matters: macOS draws the tabs as a segmented control centered
  //   on the top edge of the box; drawn after the box they lie over it.
  //
  // Given
  Window window({0, 0, 320, 200}, "tabs");

  // When
  const widgets::TabView* tabs = recorded_tabs(window, "centered tabs");

  // Then
  // neighboring tabs share a pixel (Haiku's inclusive rectangles)
  const float width = tabs->tab_frame(0).width() - 1;
  EXPECT_EQ(tabs->tab_frame(0).x0, std::floor((300 - 3 * width) / 2));
  EXPECT_EQ(tabs->tab_frame(1).x0, tabs->tab_frame(0).x0 + width);
  EXPECT_EQ(seen().order,
            (std::vector<std::string>{"box", "tab", "tab", "tab"}));
  EXPECT_EQ(seen().box.y0, std::floor(tabs->tab_height() / 2));
  EXPECT_EQ(seen().borders, look::all_borders);
  EXPECT_TRUE(label_flags("Two").has(look::ControlState::activated));
  EXPECT_FALSE(label_flags("One").has(look::ControlState::activated));
}

}  // namespace
