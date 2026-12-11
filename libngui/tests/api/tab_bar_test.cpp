/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The tab bar a look asks for (specification 18.12): Haiku's, the tabs at
// the start of their side above the box, or centered with the box running
// through their middle (ControlLook::TabBar()); the label of the selected
// tab drawn activated.

#include <libngui/widgets/tab_view.hpp>

#include <cmath>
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
  gfx::Rect box;
  BorderFlags borders;
  std::vector<std::pair<std::string, ControlStateFlags>> labels;
};
Seen gSeen;

// The stub look, recording the box, the tabs and the labels of a tab view
// into gSeen; Haiku's tab bar.
class RecordingLook : public StubLook {
 public:
  using StubLook::DrawLabel;

  LookInfo Info() const override {
    return {"recording tabs", "Recording tabs", 1, ConformanceLevel::C1, {}};
  }

  void DrawGroupFrame(DrawContext&, gfx::Rect& rect, const gfx::Color&,
                      BorderFlags borders) const override {
    gSeen.order.emplace_back("box");
    gSeen.box = rect;
    gSeen.borders = borders;
  }

  void DrawActiveTab(DrawContext&, gfx::Rect&, const gfx::Color&,
                     ControlStateFlags, BorderFlags, Border, std::int32_t,
                     std::int32_t, std::int32_t, std::int32_t) const override {
    gSeen.order.emplace_back("tab");
  }

  void DrawInactiveTab(DrawContext&, gfx::Rect&, const gfx::Color&,
                       ControlStateFlags, BorderFlags, Border, std::int32_t,
                       std::int32_t, std::int32_t,
                       std::int32_t) const override {
    gSeen.order.emplace_back("tab");
  }

  void DrawLabel(DrawContext&, std::string_view label, gfx::Rect,
                 const gfx::Color&, ControlStateFlags flags, const BAlignment&,
                 const gfx::Color*) const override {
    gSeen.labels.emplace_back(std::string(label), flags);
  }
};

// The recording look with the tabs centered and the box through them.
class CenteredLook : public RecordingLook {
 public:
  LookInfo Info() const override {
    return {"centered tabs", "Centered tabs", 1, ConformanceLevel::C1, {}};
  }

  TabBarLayout TabBar() const override {
    return {.centered = true, .overContent = true};
  }
};

// A tab view of 300 × 150 with the tabs "One", "Two" and "Three", the
// second selected, in \a window drawn by the look \a id, recorded.
BTabView* RecordedTabs(BWindow& window, std::string_view id) {
  static const bool registered =
      LookRegistry::Default().Register(
          "recording tabs",
          [] { return std::make_shared<const RecordingLook>(); }) &&
      LookRegistry::Default().Register("centered tabs", [] {
        return std::make_shared<const CenteredLook>();
      });
  (void)registered;
  EXPECT_TRUE(window.SetControlLook(id).has_value());
  auto* tabs = static_cast<BTabView*>(window.AddChild(
      std::make_unique<BTabView>(gfx::Rect{0, 0, 300, 150}, "tabs")));
  for (const char* label : {"One", "Two", "Three"}) {
    auto tab = std::make_unique<BTab>();
    tab->SetLabel(label);
    tabs->AddTab(std::make_unique<BView>(label, BViewFlag::WillDraw),
                 std::move(tab));
  }
  tabs->Select(1);

  gSeen = {};
  const FixedTextSystem text;
  const gfx::Caps caps;
  const Palette palette = Palette::Current();
  (void)tabs->RecordTree({caps, palette, text, 1});
  return tabs;
}

// The flags the label \a label was drawn with.
ControlStateFlags LabelFlags(std::string_view label) {
  for (const auto& [drawn, flags] : gSeen.labels) {
    if (drawn == label) {
      return flags;
    }
  }
  ADD_FAILURE() << "no label " << label;
  return {};
}

TEST(TabBarTest, HaikusTabsStartAboveTheBox) {
  // What is tested: A tab view of 300 × 150 with three tabs, the second
  //   selected, in a look with Haiku's tab bar (the default of TabBar()),
  //   recorded.
  // Success criteria: The first tab begins after the window spacing; the
  //   tabs are drawn before the box, which begins below them without its
  //   top border; the label of the selected tab is drawn activated, the
  //   others not, none as a control.
  // Why it matters: Haiku's looks keep their tab views; the activated label
  //   is new for every look, and Haiku's draw labels without
  //   ControlState::IsControl as before.
  //
  // Given
  BWindow window({0, 0, 320, 200}, "tabs");

  // When
  const BTabView* tabs = RecordedTabs(window, "recording tabs");

  // Then
  EXPECT_EQ(tabs->TabFrame(0).x0,
            layout::LayoutUtils::compose_spacing(layout::use_window_spacing));
  EXPECT_EQ(gSeen.order,
            (std::vector<std::string>{"tab", "tab", "tab", "box"}));
  EXPECT_EQ(gSeen.box.y0, tabs->TabHeight());
  EXPECT_EQ(gSeen.borders, kAllBorders & ~BorderFlags(Border::Top));
  EXPECT_TRUE(LabelFlags("Two").Has(ControlState::Activated));
  EXPECT_FALSE(LabelFlags("One").Has(ControlState::Activated));
  EXPECT_FALSE(LabelFlags("Three").Has(ControlState::Activated));
  EXPECT_FALSE(LabelFlags("Two").Has(ControlState::IsControl));
}

TEST(TabBarTest, ALookCanCenterTheTabsOverTheBox) {
  // What is tested: The tab view of the test above in a look that centers
  //   the tabs and runs the box through them (TabBar()).
  // Success criteria: The three tabs, each as wide as the first, lie in the
  //   middle of the 300 points: the first begins at
  //   floor((300 - 3 × width) / 2). The box is drawn first, closed on every
  //   side, from the middle of the tabs (floor(tab height / 2)); the tabs
  //   over it. The selected label is activated.
  // Why it matters: macOS draws the tabs as a segmented control centered
  //   on the top edge of the box; drawn after the box they lie over it.
  //
  // Given
  BWindow window({0, 0, 320, 200}, "tabs");

  // When
  const BTabView* tabs = RecordedTabs(window, "centered tabs");

  // Then
  // neighboring tabs share a pixel (Haiku's inclusive rectangles)
  const float width = tabs->TabFrame(0).Width() - 1;
  EXPECT_EQ(tabs->TabFrame(0).x0, std::floor((300 - 3 * width) / 2));
  EXPECT_EQ(tabs->TabFrame(1).x0, tabs->TabFrame(0).x0 + width);
  EXPECT_EQ(gSeen.order,
            (std::vector<std::string>{"box", "tab", "tab", "tab"}));
  EXPECT_EQ(gSeen.box.y0, std::floor(tabs->TabHeight() / 2));
  EXPECT_EQ(gSeen.borders, kAllBorders);
  EXPECT_TRUE(LabelFlags("Two").Has(ControlState::Activated));
  EXPECT_FALSE(LabelFlags("One").Has(ControlState::Activated));
}

}  // namespace
