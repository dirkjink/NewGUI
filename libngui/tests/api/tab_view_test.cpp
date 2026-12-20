/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// TabView and Tab: the frames of the tabs on each side and in each width
// setting, the box, the labels and the focus mark the look is asked to
// draw, the container view with and without a layout, adding, removing
// and replacing tabs, the keyboard and the mouse, and assistive
// technology.

#include "look/stub_look.hpp"
#include "support/control_window.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

// What the looks below were asked to draw.
struct Seen {
  std::vector<std::string> boxes;  // "fancy" or "plain"
  gfx::Rect box{};
  look::BorderFlags box_borders;
  std::vector<look::BorderFlags> tab_borders;
  std::vector<std::string> labels;
  std::vector<gfx::Rect> label_frames;
  std::vector<look::ControlStateFlags> label_flags;
};
Seen& seen() {
  static Seen value;
  return value;
}

// The stub look (label spacing 5), recording the boxes, tabs and labels of
// a tab view into seen; Haiku's tab bar.
class TabRecordingLook : public StubLook {
 public:
  using StubLook::draw_label;

  look::LookInfo info() const override {
    return {.id = "tab view recording",
            .display_name = "Tab view recording",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  void draw_tab_content_frame(look::DrawContext& /*unused*/, gfx::Rect& rect,
                              const gfx::Color& /*unused*/,
                              look::BorderFlags borders) const override {
    seen().boxes.emplace_back("fancy");
    seen().box = rect;
    seen().box_borders = borders;
  }

  void draw_border(look::DrawContext& /*unused*/, gfx::Rect& rect,
                   const gfx::Color& /*unused*/, BorderStyle /*unused*/,
                   look::ControlStateFlags /*unused*/,
                   look::BorderFlags borders) const override {
    seen().boxes.emplace_back("plain");
    seen().box = rect;
    seen().box_borders = borders;
  }

  void draw_active_tab(look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
                       const gfx::Color& /*unused*/,
                       look::ControlStateFlags /*unused*/,
                       look::BorderFlags borders, look::Border /*unused*/,
                       std::int32_t /*unused*/, std::int32_t /*unused*/,
                       std::int32_t /*unused*/,
                       std::int32_t /*unused*/) const override {
    seen().tab_borders.push_back(borders);
  }

  void draw_inactive_tab(look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
                         const gfx::Color& /*unused*/,
                         look::ControlStateFlags /*unused*/,
                         look::BorderFlags borders, look::Border /*unused*/,
                         std::int32_t /*unused*/, std::int32_t /*unused*/,
                         std::int32_t /*unused*/,
                         std::int32_t /*unused*/) const override {
    seen().tab_borders.push_back(borders);
  }

  void draw_label(look::DrawContext& /*unused*/, std::string_view label,
                  gfx::Rect frame, const gfx::Color& /*unused*/,
                  look::ControlStateFlags flags,
                  const layout::Alignment& /*unused*/,
                  const gfx::Color* /*unused*/) const override {
    seen().labels.emplace_back(label);
    seen().label_frames.push_back(frame);
    seen().label_flags.push_back(flags);
  }
};

// The recording look with the tabs centered, the box through them and tab
// bars 31 pixels high.
class CenteredTallLook : public TabRecordingLook {
 public:
  look::LookInfo info() const override {
    return {.id = "tab view centered tall",
            .display_name = "Tab view centered tall",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  look::TabBarLayout tab_bar() const override {
    return {.centered = true, .over_content = true};
  }

  std::optional<float> control_height(
      look::ControlKind kind, const text::TextSystem& /*text*/) const override {
    if (kind == look::ControlKind::tab_bar) {
      return 31.0F;
    }
    return std::nullopt;
  }
};

void register_looks() {
  static const bool registered =
      look::LookRegistry::get_default().add(
          "tab view recording",
          [] { return std::make_shared<const TabRecordingLook>(); }) &&
      look::LookRegistry::get_default().add("tab view centered tall", [] {
        return std::make_shared<const CenteredTallLook>();
      });
  (void)registered;
}

// \a view recorded with the fixed text system; its display list.
gfx::DisplayListRef record(View& view) {
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  return view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
}

// A tab view "tabs" of \a frame in \a width with the tabs "One", "Two" and
// "Three" (views of their names), added to \a window.
widgets::TabView* add_tabs(Window& window, gfx::Rect frame,
                           ButtonWidth width = ButtonWidth::as_usual) {
  auto* tabs = dynamic_cast<widgets::TabView*>(window.add_child(
      std::make_unique<widgets::TabView>(frame, "tabs", width)));
  for (const char* label : {"One", "Two", "Three"}) {
    tabs->add_tab(std::make_unique<View>(label, ViewFlag::will_draw));
  }
  return tabs;
}

// The first line of a draw_lines operation in \a list: its end points
// x0 y0 x1 y1, or nothing.
std::optional<gfx::Rect> first_line(const gfx::DisplayList& list) {
  static const std::regex line(
      R"(line=\(([-0-9.]+) ([-0-9.]+)\)->\(([-0-9.]+) ([-0-9.]+)\))");
  const std::string dump = gfx::dump_text(list);
  std::smatch match;
  if (!std::regex_search(dump, match, line)) {
    return std::nullopt;
  }
  return gfx::Rect{std::stof(match[1].str()), std::stof(match[2].str()),
                   std::stof(match[3].str()), std::stof(match[4].str())};
}

TEST(TabViewTest, TabFramesFollowTheSideAndTheWidthSetting) {
  // What is tested: tab_frame() of a tab view of 300 × 150 with the tabs
  //   "One", "Two" and "Three" in a look with label spacing 5 (padding 17),
  //   in each ButtonWidth on each TabSide; indexes -1 and 3.
  // Success criteria: as_usual tabs are 85 wide (5 × padding), from_widest
  //   as wide as the widest label plus padding (52), from_label each its
  //   label plus padding (38, 38, 52); they begin after the window spacing
  //   and share a pixel. Along the top they are tab_height() + 1 high from
  //   0, along the bottom up to 150, on the left from 0 and on the right up
  //   to 300 as wide; -1 and 3 give an empty rectangle.
  // Why it matters: Clicks and drawing go by these frames; Haiku's
  //   TabFrame() places tabs on all four sides.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 320, 200}, "tabs");
  ASSERT_TRUE(window.set_control_look("tab view recording").has_value());
  widgets::TabView* tabs = add_tabs(window, {0, 0, 300, 150});
  const float start =
      layout::LayoutUtils::compose_spacing(layout::use_window_spacing);
  const float h = tabs->tab_height();

  // When
  std::vector<gfx::Rect> frames;
  for (const ButtonWidth width :
       {ButtonWidth::as_usual, ButtonWidth::from_widest,
        ButtonWidth::from_label}) {
    tabs->set_tab_width(width);
    for (const widgets::TabSide side :
         {widgets::TabSide::top, widgets::TabSide::bottom,
          widgets::TabSide::left, widgets::TabSide::right}) {
      tabs->set_tab_side(side);
      frames.push_back(tabs->tab_frame(0));
      frames.push_back(tabs->tab_frame(2));
    }
  }
  const gfx::Rect before = tabs->tab_frame(-1);
  const gfx::Rect after = tabs->tab_frame(3);
  text::TextSystem::set_default(nullptr);

  // Then
  const float s = start;
  const std::vector<gfx::Rect> expected = {
      // as_usual: top, bottom, left, right
      {s, 0, s + 86, h + 1},
      {s + 170, 0, s + 256, h + 1},
      {s, 149 - h, s + 86, 150},
      {s + 170, 149 - h, s + 256, 150},
      {0, s, h + 1, s + 86},
      {0, s + 170, h + 1, s + 256},
      {299 - h, s, 300, s + 86},
      {299 - h, s + 170, 300, s + 256},
      // from_widest
      {s, 0, s + 53, h + 1},
      {s + 104, 0, s + 157, h + 1},
      {s, 149 - h, s + 53, 150},
      {s + 104, 149 - h, s + 157, 150},
      {0, s, h + 1, s + 53},
      {0, s + 104, h + 1, s + 157},
      {299 - h, s, 300, s + 53},
      {299 - h, s + 104, 300, s + 157},
      // from_label
      {s, 0, s + 39, h + 1},
      {s + 76, 0, s + 129, h + 1},
      {s, 149 - h, s + 39, 150},
      {s + 76, 149 - h, s + 129, 150},
      {0, s, h + 1, s + 39},
      {0, s + 76, h + 1, s + 129},
      {299 - h, s, 300, s + 39},
      {299 - h, s + 76, 300, s + 129},
  };
  EXPECT_EQ(frames, expected);
  EXPECT_EQ(before, (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(after, (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(tabs->tab_width(), ButtonWidth::from_label);
  EXPECT_EQ(tabs->tab_side(), widgets::TabSide::right);
}

TEST(TabViewTest, TheContainerLiesInsideTheBorderBesideTheTabs) {
  // What is tested: The container view of a tab view of 300 × 150 without
  //   a layout, its tabs on each side with a fancy border, then on top
  //   with a plain border and no border; set_tab_height(30) and again 30,
  //   then NaN, an infinite height and -5.
  // Success criteria: The container leaves the tabs (tab_height() + 1)
  //   and the border (3 fancy, 1 plain, 0 none) on each side free; with the
  //   tab height 30 it begins at 34 below a fancy top. border() and
  //   tab_side() give what was set. NaN and the infinite height keep 30,
  //   -5 is 0 (ADR-138).
  // Why it matters: The pages of the tabs fill the container; Haiku's
  //   _LayoutContainerView() keeps them off the tabs and the box.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 320, 200}, "tabs");
  ASSERT_TRUE(window.set_control_look("tab view recording").has_value());
  widgets::TabView* tabs = add_tabs(window, {0, 0, 300, 150});
  const float h = tabs->tab_height();
  const View* container = tabs->container_view();

  // When
  std::vector<gfx::Rect> frames;
  for (const widgets::TabSide side :
       {widgets::TabSide::top, widgets::TabSide::bottom, widgets::TabSide::left,
        widgets::TabSide::right}) {
    tabs->set_tab_side(side);
    frames.push_back(container->frame());
  }
  tabs->set_tab_side(widgets::TabSide::top);
  tabs->set_border(BorderStyle::plain);
  frames.push_back(container->frame());
  const BorderStyle plain = tabs->border();
  tabs->set_border(BorderStyle::none);
  frames.push_back(container->frame());
  tabs->set_border(BorderStyle::none);
  tabs->set_border(BorderStyle::fancy);
  tabs->set_tab_height(25);
  tabs->set_tab_height(30);
  tabs->set_tab_height(30);
  frames.push_back(container->frame());
  const float set_height = tabs->tab_height();
  tabs->set_tab_height(std::numeric_limits<float>::quiet_NaN());
  tabs->set_tab_height(std::numeric_limits<float>::infinity());
  const float kept_height = tabs->tab_height();
  tabs->set_tab_height(-5);
  const float negative_height = tabs->tab_height();
  text::TextSystem::set_default(nullptr);

  // Then
  const std::vector<gfx::Rect> expected = {
      {3, h + 3, 297, 147}, {3, 3, 297, 147 - h}, {h + 3, 3, 297, 147},
      {3, 3, 297 - h, 147}, {1, h + 1, 299, 149}, {0, h, 300, 150},
      {3, 33, 297, 147},
  };
  EXPECT_EQ(frames, expected);
  EXPECT_EQ(plain, BorderStyle::plain);
  EXPECT_EQ(set_height, 30);
  EXPECT_EQ(kept_height, 30);
  EXPECT_EQ(negative_height, 0);
}

TEST(TabViewTest, TheLookDrawsTheBoxTabsAndLabelsOnEverySide) {
  // What is tested: Recording a tab view of 300 × 150 with three tabs, the
  //   second selected and the third disabled, on each side; then with a
  //   plain border and with none.
  // Success criteria: The fancy box leaves out the border of the tab side
  //   and begins beyond the tabs (tab_height()). Every tab has the borders
  //   along its side and none at the ends (they do not touch the view's
  //   edges). On the left and right the label frames are turned: as wide
  //   as the tab is high. The selected label is activated, the disabled one
  //   disabled. A plain border is drawn with draw_border(), none not at
  //   all.
  // Why it matters: Haiku's DrawBox() and DrawTabs() on four sides; the
  //   labels of side tabs read along the side.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 320, 200}, "tabs");
  ASSERT_TRUE(window.set_control_look("tab view recording").has_value());
  widgets::TabView* tabs = add_tabs(window, {0, 0, 300, 150});
  tabs->select(1);
  tabs->tab_at(2)->set_enabled(false);
  const float h = tabs->tab_height();

  // When
  std::vector<Seen> drawn;
  for (const widgets::TabSide side :
       {widgets::TabSide::top, widgets::TabSide::bottom, widgets::TabSide::left,
        widgets::TabSide::right}) {
    tabs->set_tab_side(side);
    seen() = {};
    (void)record(*tabs);
    drawn.push_back(seen());
  }
  const gfx::Rect left_tab = [&] {
    tabs->set_tab_side(widgets::TabSide::left);
    return tabs->tab_frame(0);
  }();
  tabs->set_tab_side(widgets::TabSide::top);
  tabs->set_border(BorderStyle::plain);
  seen() = {};
  (void)record(*tabs);
  const Seen plain = seen();
  tabs->set_border(BorderStyle::none);
  seen() = {};
  (void)record(*tabs);
  const Seen none = seen();
  text::TextSystem::set_default(nullptr);

  // Then
  const look::BorderFlags all = look::all_borders;
  EXPECT_EQ(drawn[0].box_borders, all & ~look::BorderFlags(look::Border::top));
  EXPECT_EQ(drawn[0].box.y0, h);
  EXPECT_EQ(drawn[1].box_borders,
            all & ~look::BorderFlags(look::Border::bottom));
  EXPECT_EQ(drawn[1].box.y1, 150 - h);
  EXPECT_EQ(drawn[2].box_borders, all & ~look::BorderFlags(look::Border::left));
  EXPECT_EQ(drawn[2].box.x0, h);
  EXPECT_EQ(drawn[3].box_borders,
            all & ~look::BorderFlags(look::Border::right));
  EXPECT_EQ(drawn[3].box.x1, 300 - h);
  const look::BorderFlags across = look::Border::top | look::Border::bottom;
  const look::BorderFlags along = look::Border::left | look::Border::right;
  EXPECT_EQ(drawn[0].tab_borders,
            (std::vector<look::BorderFlags>{across, across, across}));
  EXPECT_EQ(drawn[2].tab_borders,
            (std::vector<look::BorderFlags>{along, along, along}));
  ASSERT_EQ(drawn[2].label_frames.size(), 3U);
  EXPECT_EQ(drawn[2].label_frames[0].width(), left_tab.height());
  EXPECT_EQ(drawn[2].label_frames[0].height(), left_tab.width());
  EXPECT_EQ(drawn[3].label_frames[0].width(), left_tab.height());
  EXPECT_EQ(drawn[0].label_frames[0].width(), drawn[0].label_frames[0].width());
  EXPECT_EQ(drawn[0].labels, (std::vector<std::string>{"One", "Two", "Three"}));
  EXPECT_FALSE(drawn[0].label_flags[0].has(look::ControlState::activated));
  EXPECT_TRUE(drawn[0].label_flags[1].has(look::ControlState::activated));
  EXPECT_TRUE(drawn[0].label_flags[2].has(look::ControlState::disabled));
  EXPECT_EQ(plain.boxes, (std::vector<std::string>{"plain"}));
  EXPECT_EQ(plain.box_borders, all & ~look::BorderFlags(look::Border::top));
  EXPECT_TRUE(none.boxes.empty());
}

TEST(TabViewTest, CenteredTabsTouchingTheEdgesGetTheirEndBorders) {
  // What is tested: A tab view of 256 × 256 with three tabs 85 wide in a
  //   look that centers the tabs, runs the box through them and makes the
  //   tab bar 31 high, recorded on each side.
  // Success criteria: tab_height() is the look's height less one (30). The
  //   three tabs fill the side: the first has the start border, the last
  //   the end border. The box is closed on every side and begins in the
  //   middle of the tabs (15 in from the tab side).
  // Why it matters: A look that centers its tabs (18.12) gets the outer
  //   borders of a segmented control where the tabs reach the edges.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 320, 300}, "tabs");
  ASSERT_TRUE(window.set_control_look("tab view centered tall").has_value());
  widgets::TabView* tabs = add_tabs(window, {0, 0, 256, 256});

  // When
  std::vector<Seen> drawn;
  for (const widgets::TabSide side :
       {widgets::TabSide::top, widgets::TabSide::bottom, widgets::TabSide::left,
        widgets::TabSide::right}) {
    tabs->set_tab_side(side);
    seen() = {};
    (void)record(*tabs);
    drawn.push_back(seen());
  }
  const float height = tabs->tab_height();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(height, 30);
  const look::BorderFlags across = look::Border::top | look::Border::bottom;
  const look::BorderFlags along = look::Border::left | look::Border::right;
  EXPECT_EQ(drawn[0].tab_borders,
            (std::vector<look::BorderFlags>{across | look::Border::left, across,
                                            across | look::Border::right}));
  EXPECT_EQ(drawn[2].tab_borders,
            (std::vector<look::BorderFlags>{along | look::Border::top, along,
                                            along | look::Border::bottom}));
  for (const Seen& one : drawn) {
    EXPECT_EQ(one.box_borders, look::all_borders);
  }
  EXPECT_EQ(drawn[0].box.y0, 15);
  EXPECT_EQ(drawn[1].box.y1, 256 - 15);
  EXPECT_EQ(drawn[2].box.x0, 15);
  EXPECT_EQ(drawn[3].box.x1, 256 - 15);
}

TEST(TabViewTest, TheFocusMarkUnderlinesTheFocusedTabsLabel) {
  // What is tested: A focused tab view of 300 × 150 with the second tab
  //   selected, recorded on each side; the focus moved to the first tab;
  //   then unfocused.
  // Success criteria: A line as long as the label "Two" (21) runs 3
  //   pixels inside the tab's inner edge, across the tab on the top and
  //   bottom, along it on the left and right; for the unselected first tab
  //   ("One") 2 pixels inside. Unfocused, no line is drawn.
  // Why it matters: Keyboard users see which tab Enter would select;
  //   Haiku's DrawFocusMark().
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 320, 200}, "tabs");
  ASSERT_TRUE(window.set_control_look("tab view recording").has_value());
  widgets::TabView* tabs = add_tabs(window, {0, 0, 300, 150});
  tabs->select(1);
  tabs->make_focus(true);

  // When
  // no line: an impossible one
  const gfx::Rect missing{-1, -1, -1, -1};
  std::vector<gfx::Rect> lines;
  std::vector<gfx::Rect> frames;
  for (const widgets::TabSide side :
       {widgets::TabSide::top, widgets::TabSide::bottom, widgets::TabSide::left,
        widgets::TabSide::right}) {
    tabs->set_tab_side(side);
    lines.push_back(first_line(*record(*tabs)).value_or(missing));
    frames.push_back(tabs->tab_frame(1));
  }
  tabs->set_tab_side(widgets::TabSide::top);
  tabs->set_focus_tab(0, true);
  const std::int32_t focus = tabs->focus_tab();
  const gfx::Rect first = first_line(*record(*tabs)).value_or(missing);
  const gfx::Rect first_frame = tabs->tab_frame(0);
  tabs->make_focus(false);
  const std::int32_t unfocused = tabs->focus_tab();
  const std::optional<gfx::Rect> no_line = first_line(*record(*tabs));
  text::TextSystem::set_default(nullptr);

  // Then (the line through pixel centers, inclusive frames: x1 - 1)
  ASSERT_EQ(lines.size(), 4U);
  for (const gfx::Rect& line : lines) {
    ASSERT_NE(line, missing);
  }
  EXPECT_EQ(lines[0].y0, lines[0].y1);
  EXPECT_EQ(lines[0].x1 - lines[0].x0, 21);
  EXPECT_EQ(lines[0].y0, frames[0].y1 - 1 - 3 + 0.5F);
  EXPECT_EQ(lines[1].y0, frames[1].y0 + 3 + 0.5F);
  EXPECT_EQ(lines[2].x0, lines[2].x1);
  EXPECT_EQ(lines[2].y1 - lines[2].y0, 21);
  EXPECT_EQ(lines[2].x0, frames[2].x1 - 1 - 3 + 0.5F);
  EXPECT_EQ(lines[3].x0, frames[3].x0 + 3 + 0.5F);
  EXPECT_EQ(focus, 0);
  EXPECT_EQ(first.y0, first_frame.y1 - 1 - 2 + 0.5F);
  EXPECT_EQ(unfocused, -1);
  EXPECT_FALSE(no_line.has_value());
}

TEST(TabViewTest, TabsAreAddedRemovedAndReplaced) {
  // What is tested: A tab view without a layout, outside a window: three
  //   tabs added; a press on the second tab; select(7) and select(-5);
  //   set_focus_tab() 5 and -3; the third relabeled; the first removed;
  //   the selected tab's view replaced, an unselected tab's view replaced;
  //   set_view() with nothing; remove_tab(-1); all
  //   tabs removed, select(0) then; a tab with a view outside a tab view
  //   labeled, disabled, selected without an owner and deselected; a Tab
  //   without a view labeled, enabled twice.
  // Success criteria: Outside a window nothing is selected until the press
  //   selects the second tab; select(7) and select(-5) keep the selection
  //   and the focus (API consistency analysis 2026-12-16T15-02-14, finding 37);
  //   the focus wraps from 5 to the first tab and from -3 to the last; the new
  //   label is the tab's; removing a tab before the selection moves it back;
  //   the selected tab's new view is in the container, the old one given back
  //   out of it (ADR-138; Haiku deleted it), an unselected tab's new view is
  //   not and its old one comes back too; set_view() with nothing gives
  //   nothing; without a view a tab keeps an empty label. Removing the last tab
  //   leaves no selection and no focus, and select(0) finds nothing to select;
  //   removed tabs give their views back. A loose tab takes its label and
  //   state.
  // Why it matters: Applications build and rebuild tab views at run time;
  //   NewGUI's ownership (the tab owns its view while it is not shown) must
  //   hold through every change.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::TabView tabs({0, 0, 300, 150}, "tabs");
  for (const char* label : {"One", "Two", "Three"}) {
    tabs.add_tab(std::make_unique<View>(label, ViewFlag::will_draw));
  }

  // When
  const std::int32_t initial = tabs.selection();
  tabs.mouse_down({tabs.tab_frame(1).x0 + 2, 2});
  const std::int32_t clicked = tabs.selection();
  const std::int32_t focus_before_bad = tabs.focus_tab();
  tabs.select(7);
  tabs.select(-5);
  const std::int32_t kept = tabs.selection();
  const std::int32_t focus_after_bad = tabs.focus_tab();
  tabs.set_focus_tab(5, true);
  const std::int32_t focus_past = tabs.focus_tab();
  tabs.set_focus_tab(-3, true);
  const std::int32_t focus_before = tabs.focus_tab();
  tabs.tab_at(2)->set_label("Drei");
  const std::string relabeled = tabs.tab_at(2)->label();
  std::unique_ptr<widgets::Tab> first = tabs.remove_tab(0);
  const std::int32_t moved = tabs.selection();
  View* const first_view = first->view();
  const bool first_selected = first->is_selected();
  widgets::Tab* selected = tabs.tab_at(0);
  const std::unique_ptr<View> old_shown =
      selected->set_view(std::make_unique<View>("Deux", ViewFlag::will_draw));
  View* const deux = tabs.view_for_tab(0);
  const bool deux_shown = deux->parent() == tabs.container_view();
  widgets::Tab* other = tabs.tab_at(1);
  const std::unique_ptr<View> old_hidden =
      other->set_view(std::make_unique<View>("Trois", ViewFlag::will_draw));
  const bool trois_shown = tabs.view_for_tab(1)->parent() != nullptr;
  const bool nothing_back = other->set_view(nullptr) == nullptr;
  const std::string trois_label = other->label();
  const std::unique_ptr<widgets::Tab> none = tabs.remove_tab(-1);
  const std::unique_ptr<widgets::Tab> beyond = tabs.remove_tab(5);
  View* const nothing = tabs.view_for_tab(5);
  std::unique_ptr<widgets::Tab> last = tabs.remove_tab(1);
  std::unique_ptr<widgets::Tab> only = tabs.remove_tab(0);
  const std::int32_t empty_selection = tabs.selection();
  const std::int32_t empty_focus = tabs.focus_tab();
  tabs.select(0);
  const std::int32_t still_empty = tabs.selection();
  widgets::Tab loose(std::make_unique<View>("loose", ViewFlag::will_draw));
  loose.set_label("Loose");
  loose.set_enabled(false);
  loose.select(nullptr);
  const bool loose_selected = loose.is_selected();
  loose.deselect();
  widgets::Tab bare;
  bare.set_label("ignored");
  bare.set_enabled(false);
  bare.set_enabled(false);
  bare.make_focus(true);
  bare.deselect();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(focus_after_bad, focus_before_bad);
  EXPECT_EQ(initial, -1);
  EXPECT_EQ(clicked, 1);
  EXPECT_EQ(kept, 1);
  EXPECT_EQ(focus_past, 0);
  EXPECT_EQ(focus_before, 2);
  EXPECT_EQ(relabeled, "Drei");
  EXPECT_EQ(moved, 0);
  EXPECT_EQ(first_view->name(), "One");
  EXPECT_EQ(first_view->parent(), nullptr);
  EXPECT_FALSE(first_selected);
  EXPECT_EQ(deux->name(), "Deux");
  EXPECT_TRUE(deux_shown);
  ASSERT_NE(old_shown, nullptr);
  EXPECT_EQ(old_shown->name(), "Two");
  EXPECT_EQ(old_shown->parent(), nullptr);
  ASSERT_NE(old_hidden, nullptr);
  EXPECT_EQ(old_hidden->name(), "Three");
  EXPECT_TRUE(nothing_back);
  EXPECT_EQ(tabs.container_view()->count_children(), 0);
  EXPECT_FALSE(trois_shown);
  EXPECT_EQ(trois_label, "Trois");
  EXPECT_EQ(none, nullptr);
  EXPECT_EQ(beyond, nullptr);
  EXPECT_EQ(still_empty, -1);
  EXPECT_EQ(loose.label(), "Loose");
  EXPECT_FALSE(loose.is_enabled());
  EXPECT_TRUE(loose_selected);
  EXPECT_FALSE(loose.is_selected());
  EXPECT_EQ(nothing, nullptr);
  EXPECT_EQ(last->view()->name(), "Trois");
  EXPECT_EQ(only->view()->name(), "Deux");
  EXPECT_EQ(empty_selection, -1);
  EXPECT_EQ(empty_focus, -1);
  EXPECT_EQ(tabs.count_tabs(), 0);
  EXPECT_EQ(bare.label(), "");
  EXPECT_FALSE(bare.is_enabled());
  EXPECT_TRUE(bare.is_focus());
  EXPECT_EQ(bare.view(), nullptr);
  EXPECT_EQ(tabs.index_of(nullptr), -1);
  EXPECT_EQ(tabs.index_of(&bare), -1);
}

TEST(TabViewTest, RemovingTheSelectedFirstTabSelectsTheNextOne) {
  // What is tested: A tab view of One and Two in a window, One selected;
  //   One removed.
  // Success criteria: Two is selected at index 0 and its view is in the
  //   container.
  // Why it matters: remove_tab() reached the new selection by selecting
  //   -1, which select() no longer takes as "the selected index again"
  //   (API consistency analysis 2026-12-16T15-02-14, finding 37).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 150}, "window");
  auto* tabs = dynamic_cast<widgets::TabView*>(window.add_child(
      std::make_unique<widgets::TabView>(gfx::Rect{0, 0, 300, 150}, "tabs")));
  ASSERT_NE(tabs, nullptr);
  for (const char* label : {"One", "Two"}) {
    tabs->add_tab(std::make_unique<View>(label, ViewFlag::will_draw));
  }
  tabs->select(0);

  // When
  const std::unique_ptr<widgets::Tab> removed = tabs->remove_tab(0);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(tabs->selection(), 0);
  ASSERT_NE(tabs->tab_at(0), nullptr);
  EXPECT_TRUE(tabs->tab_at(0)->is_selected());
  ASSERT_NE(tabs->view_for_tab(0), nullptr);
  EXPECT_EQ(tabs->view_for_tab(0)->parent(), tabs->container_view());
}

TEST(TabViewTest, ALayoutedTabViewShowsItsPagesAsCards) {
  // What is tested: A tab view made for layouts (TabView(name)) with two
  //   tabs: its insets on each side and with each border; select(1); the
  //   selected tab's view replaced; the first tab removed; its sizes.
  // Success criteria: The group layout keeps the border on three sides
  //   and the border, the tab height less the top offset (1 fancy, 0
  //   plain, -1 none) on the tab side. The card layout shows the selected
  //   tab's view, also its replacement at the same place; a removed tab
  //   gets its view back out of the cards. The sizes are the layout's.
  // Why it matters: Layouted windows are the usual case; Haiku's tab view
  //   hides the pages in a BCardLayout and insets its group layout.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::TabView tabs("tabs");
  tabs.add_tab(std::make_unique<View>("One", ViewFlag::will_draw));
  tabs.add_tab(std::make_unique<View>("Two", ViewFlag::will_draw));
  auto* group = dynamic_cast<layout::GroupLayout*>(tabs.get_layout());
  ASSERT_NE(group, nullptr);
  auto* cards =
      dynamic_cast<layout::CardLayout*>(tabs.container_view()->get_layout());
  ASSERT_NE(cards, nullptr);
  const float h = tabs.tab_height();
  const auto insets = [group] {
    gfx::Rect rect{0, 0, 0, 0};
    rect.x0 = group->insets().left;
    rect.y0 = group->insets().top;
    rect.x1 = group->insets().right;
    rect.y1 = group->insets().bottom;
    return rect;
  };

  // When
  std::vector<gfx::Rect> sides;
  for (const widgets::TabSide side :
       {widgets::TabSide::top, widgets::TabSide::bottom, widgets::TabSide::left,
        widgets::TabSide::right}) {
    tabs.set_tab_side(side);
    sides.push_back(insets());
  }
  tabs.set_tab_side(widgets::TabSide::top);
  tabs.set_border(BorderStyle::plain);
  const gfx::Rect plain = insets();
  tabs.set_border(BorderStyle::none);
  const gfx::Rect none = insets();
  tabs.set_border(BorderStyle::fancy);
  tabs.select(1);
  const std::string shown = cards->visible_item()->view()->name();
  (void)tabs.tab_at(1)->set_view(
      std::make_unique<View>("Zwei", ViewFlag::will_draw));
  const std::string replaced = cards->visible_item()->view()->name();
  std::unique_ptr<widgets::Tab> removed = tabs.remove_tab(0);
  const std::int32_t after_remove = tabs.selection();
  const bool back =
      removed->view() != nullptr && removed->view()->parent() == nullptr;
  const gfx::Size min = tabs.min_size();
  const gfx::Size max = tabs.max_size();
  const gfx::Size preferred = tabs.preferred_size();
  const gfx::Size layout_min = group->min_size();
  const gfx::Size layout_max = group->max_size();
  const gfx::Size layout_preferred = group->preferred_size();
  text::TextSystem::set_default(nullptr);

  // Then
  const std::vector<gfx::Rect> expected = {{3, 3 + h - 1, 3, 3},
                                           {3, 3, 3, 3 + h - 1},
                                           {3 + h - 1, 3, 3, 3},
                                           {3, 3, 3 + h - 1, 3}};
  EXPECT_EQ(sides, expected);
  EXPECT_EQ(plain, (gfx::Rect{1, 1 + h, 1, 1}));
  EXPECT_EQ(none, (gfx::Rect{0, h + 1, 0, 0}));
  EXPECT_EQ(shown, "Two");
  EXPECT_EQ(replaced, "Zwei");
  EXPECT_EQ(after_remove, 0);
  EXPECT_TRUE(back);
  EXPECT_EQ(min, layout_min);
  EXPECT_EQ(max, layout_max);
  EXPECT_EQ(preferred, layout_preferred);
}

TEST(TabViewTest, ALayoutedTabWithoutAViewHasACardOfItsOwn) {
  // What is tested: A tab view made for layouts: a tab without a view
  //   added, then the tabs with the views "One" and "Two"; each tab
  //   selected in turn; the first tab given the view "Late" and selected
  //   again; a fourth tab without a view added and removed, then the
  //   first tab removed.
  // Success criteria: Every tab has one card at its own index: three
  //   cards for three tabs, and selecting a tab shows its view, or an
  //   empty card for the tab without one. view_for_tab() gives the views.
  //   The late view takes the place of the empty card. A removed tab takes
  //   its card along, and its view out of the cards.
  // Why it matters: A tab without a view added no card: the tabs behind
  //   it asked for a card index the layout refused, which destroyed their
  //   page while the tab went on pointing to it (a heap use after free,
  //   at the latest when the tab view went).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::TabView tabs("tabs");
  auto* cards =
      dynamic_cast<layout::CardLayout*>(tabs.container_view()->get_layout());
  ASSERT_NE(cards, nullptr);
  const auto shown = [cards]() -> std::string {
    layout::LayoutItem* item = cards->visible_item();
    if (item == nullptr) {
      return "no card";
    }
    const View* view = item->view();
    return view != nullptr ? view->name() : "empty";
  };

  // When
  tabs.add_tab(nullptr);
  tabs.add_tab(std::make_unique<View>("One", ViewFlag::will_draw));
  tabs.add_tab(std::make_unique<View>("Two", ViewFlag::will_draw));
  const std::int32_t three_cards = cards->count_items();
  std::vector<std::string> pages;
  for (const std::int32_t index : {1, 0, 2}) {
    tabs.select(index);
    pages.push_back(shown());
  }
  const std::string second =
      tabs.view_for_tab(1) != nullptr ? tabs.view_for_tab(1)->name() : "none";
  const std::string third =
      tabs.view_for_tab(2) != nullptr ? tabs.view_for_tab(2)->name() : "none";
  const std::unique_ptr<View> none =
      tabs.tab_at(0)->set_view(std::make_unique<View>("Late"));
  const std::int32_t still_three = cards->count_items();
  tabs.select(0);
  const std::string late = shown();
  tabs.add_tab(nullptr);
  const std::int32_t four_cards = cards->count_items();
  const std::unique_ptr<widgets::Tab> empty = tabs.remove_tab(3);
  const std::int32_t three_again = cards->count_items();
  const std::unique_ptr<widgets::Tab> first = tabs.remove_tab(0);
  const std::int32_t two_cards = cards->count_items();
  const bool taken_out =
      first->view() != nullptr && first->view()->parent() == nullptr;
  tabs.select(1);
  const std::string last = shown();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(three_cards, 3);
  EXPECT_EQ(pages, (std::vector<std::string>{"One", "empty", "Two"}));
  EXPECT_EQ(second, "One");
  EXPECT_EQ(third, "Two");
  EXPECT_EQ(none, nullptr);
  EXPECT_EQ(still_three, 3);
  EXPECT_EQ(late, "Late");
  EXPECT_EQ(four_cards, 4);
  EXPECT_EQ(empty->view(), nullptr);
  EXPECT_EQ(three_again, 3);
  EXPECT_EQ(two_cards, 2);
  EXPECT_TRUE(taken_out);
  EXPECT_EQ(last, "Two");
}

TEST(TabViewTest, WithoutALayoutTheSizesAddTheTabsAndTheBorder) {
  // What is tested: min_size(), max_size() and preferred_size() of a tab
  //   view without a layout, with three tabs (as_usual) in a look with
  //   label spacing 5.
  // Success criteria: The width is the larger of the first two tabs
  //   (Haiku's inclusive widths, 85 each, plus 1) and the container's
  //   width plus the fancy border on both sides; the height the tab height
  //   plus the container's plus the border; unlimited stays unlimited.
  // Why it matters: A tab view placed in a window without a layout asks
  //   these sizes; Haiku's _TabsMinSize() keeps two tabs visible.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 320, 200}, "tabs");
  ASSERT_TRUE(window.set_control_look("tab view recording").has_value());
  widgets::TabView* tabs = add_tabs(window, {0, 0, 300, 150});
  View* container = tabs->container_view();
  const float h = tabs->tab_height();

  // When
  const gfx::Size min = tabs->min_size();
  const gfx::Size max = tabs->max_size();
  const gfx::Size preferred = tabs->preferred_size();
  const gfx::Size container_min = container->min_size();
  const gfx::Size container_preferred = container->preferred_size();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(min.w, std::max(85.0F + 85.0F, container_min.w - 1 + 6) + 1);
  EXPECT_EQ(min.h, h + container_min.h - 1 + 6 + 1);
  EXPECT_EQ(preferred.h, h + container_preferred.h - 1 + 6 + 1);
  EXPECT_EQ(max.w, layout::size_unlimited);
  EXPECT_EQ(max.h, layout::size_unlimited);
}

// The tab view "tabs" of 300 × 150 at (0, 0) with three tabs, the second
// selected.
void build_tabs(Window& window) {
  auto tabs =
      std::make_unique<widgets::TabView>(gfx::Rect{0, 0, 300, 150}, "tabs");
  for (const char* label : {"One", "Two", "Three"}) {
    tabs->add_tab(std::make_unique<View>(label, ViewFlag::will_draw));
  }
  (void)window.add_child(std::move(tabs));
}

// The selection and the focused tab of the tab view "tabs".
std::pair<std::int32_t, std::int32_t> state(ControlWindow& window) {
  return window.with<widgets::TabView>("tabs", [](widgets::TabView& tabs) {
    return std::pair{tabs.selection(), tabs.focus_tab()};
  });
}

TEST(TabViewTest, KeysMoveTheFocusAndSelect) {
  // What is tested: A focused tab view in a running window, its first tab
  //   selected on attaching: Left (wrapping to the last), Down, Right
  //   twice (wrapping to the first), Up, Enter, Left and space, "x"; then
  //   hidden, Right; shown, no key at all.
  // Success criteria: The arrows move the focus around and wrap, without
  //   selecting; Enter and space select the focused tab; other keys and a
  //   hidden tab view change nothing.
  // Why it matters: Haiku's tab view is navigable by keyboard alone.
  //
  // Given
  ControlWindow window("Tabs", {100, 100, 420, 300}, build_tabs);
  (void)window.with<widgets::TabView>("tabs", [](widgets::TabView& tabs) {
    tabs.make_focus(true);
    return true;
  });

  // When
  const auto initial = state(window);
  window.key(keys::left_arrow);
  const auto wrapped = state(window);
  window.key(keys::down_arrow);
  const auto down = state(window);
  window.key(keys::right_arrow);
  window.key(keys::right_arrow);
  const auto around = state(window);
  window.key(keys::up_arrow);
  const auto up = state(window);
  window.key(keys::enter);
  const auto entered = state(window);
  window.key(keys::left_arrow);
  window.key(keys::space);
  const auto spaced = state(window);
  window.key('x');
  const auto other = state(window);
  (void)window.with<widgets::TabView>("tabs", [](widgets::TabView& tabs) {
    tabs.hide();
    tabs.key_down(std::string(1, keys::right_arrow));
    tabs.show();
    tabs.key_down("");
    return true;
  });
  const auto hidden = state(window);

  // Then
  EXPECT_EQ(initial, (std::pair{0, 0}));
  EXPECT_EQ(wrapped, (std::pair{0, 2}));
  EXPECT_EQ(down, (std::pair{0, 1}));
  EXPECT_EQ(around, (std::pair{0, 0}));
  EXPECT_EQ(up, (std::pair{0, 1}));
  EXPECT_EQ(entered, (std::pair{1, 1}));
  EXPECT_EQ(spaced, (std::pair{0, 0}));
  EXPECT_EQ(other, (std::pair{0, 0}));
  EXPECT_EQ(hidden, (std::pair{0, 0}));
}

TEST(TabViewTest, ClicksAndTheBackAndForwardButtonsSelect) {
  // What is tested: In a running window: a click on the third tab, on it
  //   again, beside the tabs; there the back mouse button three times, the
  //   forward button three times.
  // Success criteria: The click selects the tab under it; a click on the
  //   selected tab or outside the tabs changes nothing. Back goes to the
  //   previous tab and stops at the first, forward to the next and stops at
  //   the last.
  // Why it matters: Haiku's tab view follows mice with back and forward
  //   buttons (B_MOUSE_BUTTON(4) and (5)) as browsers do.
  //
  // Given
  ControlWindow window("Tabs", {100, 100, 420, 300}, build_tabs);
  const gfx::Rect third = window.with<widgets::TabView>(
      "tabs", [](widgets::TabView& tabs) { return tabs.tab_frame(2); });
  const gfx::Point on_third{third.x0 + 5, third.y0 + 5};
  // on the tab view beside the tabs, above the container view
  const gfx::Point beside{295, 5};
  constexpr MouseButton back = MouseButton::back;
  constexpr MouseButton forward = MouseButton::forward;

  // When
  window.click(on_third);
  const std::int32_t clicked = state(window).first;
  window.click(on_third);
  window.click(beside);
  const std::int32_t again = state(window).first;
  std::vector<std::int32_t> backs;
  for (int i = 0; i < 3; i++) {
    window.click(beside, back);
    backs.push_back(state(window).first);
  }
  std::vector<std::int32_t> forwards;
  for (int i = 0; i < 3; i++) {
    window.click(beside, forward);
    forwards.push_back(state(window).first);
  }

  // Then
  EXPECT_EQ(clicked, 2);
  EXPECT_EQ(again, 2);
  EXPECT_EQ(backs, (std::vector<std::int32_t>{1, 0, 0}));
  EXPECT_EQ(forwards, (std::vector<std::int32_t>{1, 2, 2}));
}

TEST(TabViewTest, TheUserCannotSelectADisabledTab) {
  // What is tested: In a running window, the focused tab view with its
  //   second tab disabled and the first selected: a click on the second
  //   tab; the forward mouse button, then the back button; Right and
  //   Enter, which focus the second tab; then select(1) called.
  // Success criteria: The click changes nothing. Forward goes past the
  //   disabled tab to the third, back to the first again. The keys focus
  //   the disabled tab, but Enter does not select it. select() does.
  // Why it matters: Assistive technology was refused a disabled tab while
  //   the mouse and the keys selected it; a disabled tab has one meaning
  //   for every way the user has, and the program still decides.
  //
  // Given
  ControlWindow window("Tabs", {100, 100, 420, 300}, build_tabs);
  const gfx::Rect second =
      window.with<widgets::TabView>("tabs", [](widgets::TabView& tabs) {
        tabs.make_focus(true);
        tabs.tab_at(1)->set_enabled(false);
        return tabs.tab_frame(1);
      });
  const gfx::Point on_second{second.x0 + 5, second.y0 + 5};
  const gfx::Point beside{295, 5};
  constexpr MouseButton back = MouseButton::back;
  constexpr MouseButton forward = MouseButton::forward;

  // When
  window.click(on_second);
  const std::int32_t clicked = state(window).first;
  window.click(beside, forward);
  const std::int32_t went_forward = state(window).first;
  window.click(beside, back);
  const std::int32_t went_back = state(window).first;
  window.key(keys::right_arrow);
  window.key(keys::enter);
  const auto entered = state(window);
  const std::int32_t by_program =
      window.with<widgets::TabView>("tabs", [](widgets::TabView& tabs) {
        tabs.select(1);
        return tabs.selection();
      });

  // Then
  EXPECT_EQ(clicked, 0);
  EXPECT_EQ(went_forward, 2);
  EXPECT_EQ(went_back, 0);
  EXPECT_EQ(entered, (std::pair{0, 1}));
  EXPECT_EQ(by_program, 1);
}

TEST(TabViewTest, ANewLookSetsTheTabHeightUnlessItWasSet) {
  // What is tested: A tab view in a window whose look changes to one with
  //   tab bars 31 high, told by msg_look_changed; then with
  //   set_tab_height(20) and the look changed again; the window activated
  //   while the tab view has the focus.
  // Success criteria: Without a height of its own the tabs take the new
  //   look's height (30) and the container moves below them; after
  //   set_tab_height() the look's height no longer counts.
  // Why it matters: Looks set the height of tab bars (18.13); an
  //   application's explicit height wins.
  //
  // Given
  register_looks();
  ControlWindow window("Tabs", {100, 100, 420, 300}, [](Window& w) {
    (void)w.set_control_look("tab view recording");
    build_tabs(w);
  });
  const float before = window.with<widgets::TabView>(
      "tabs", [](widgets::TabView& tabs) { return tabs.tab_height(); });

  // When
  const auto change = [&window](std::string_view id) {
    return window.with<widgets::TabView>("tabs", [id](widgets::TabView& tabs) {
      (void)tabs.window()->set_control_look(id);
      Message changed(msg_look_changed);
      tabs.message_received(&changed);
      return std::pair{tabs.tab_height(), tabs.container_view()->frame().y0};
    });
  };
  const auto tall = change("tab view centered tall");
  (void)window.with<widgets::TabView>("tabs", [](widgets::TabView& tabs) {
    tabs.set_tab_height(20);
    Message other(four_char_code("othr"));
    tabs.message_received(&other);
    tabs.make_focus(true);
    tabs.window_activated(true);
    return true;
  });
  const auto own = change("tab view recording");

  // Then
  EXPECT_NE(before, 30);
  EXPECT_EQ(tall.first, 30);
  EXPECT_EQ(tall.second, 30 + 3);
  EXPECT_EQ(own.first, 20);
  EXPECT_EQ(own.second, 20 + 3);
}

TEST(TabViewTest, AssistiveTechnologyListsAndSelectsTheTabs) {
  // What is tested: The accessible info and items of a tab view with three
  //   tabs, the first selected and the third disabled; clicks through
  //   perform_accessible_item_action() on the second, the disabled third
  //   and a missing fifth tab, and focus on the second.
  // Success criteria: A tab_list with three tabs named by their labels at
  //   their frames, the first selected, the third disabled without click.
  //   The click selects the second; the disabled tab is not_supported, the
  //   missing one not_found; focus is left to View (an error).
  // Why it matters: Screen readers switch tabs as a mouse does.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 320, 200}, "tabs");
  widgets::TabView* tabs = add_tabs(window, {0, 0, 300, 150});
  tabs->tab_at(2)->set_enabled(false);
  tabs->tab_at(2)->set_enabled(false);

  // When
  accessibility::AccessibleInfo info;
  tabs->get_accessible_info(&info);
  std::vector<accessibility::AccessibleItem> items;
  tabs->get_accessible_items(&items);
  tabs->get_accessible_items(nullptr);
  tabs->get_accessible_info(nullptr);
  const auto click = tabs->perform_accessible_item_action(
      1, accessibility::AccessibleAction::click, Message());
  const std::int32_t selected = tabs->selection();
  const auto disabled = tabs->perform_accessible_item_action(
      2, accessibility::AccessibleAction::click, Message());
  const auto missing = tabs->perform_accessible_item_action(
      5, accessibility::AccessibleAction::click, Message());
  const auto focus = tabs->perform_accessible_item_action(
      1, accessibility::AccessibleAction::focus, Message());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(info.role, accessibility::AccessibleRole::tab_list);
  ASSERT_EQ(items.size(), 3U);
  EXPECT_EQ(items[0].info.role, accessibility::AccessibleRole::tab);
  EXPECT_EQ(items[1].info.name, "Two");
  EXPECT_TRUE(
      items[0].info.states.has(accessibility::AccessibleState::selected));
  EXPECT_FALSE(
      items[1].info.states.has(accessibility::AccessibleState::selected));
  EXPECT_TRUE(
      items[2].info.states.has(accessibility::AccessibleState::disabled));
  EXPECT_FALSE(
      items[2].info.actions.has(accessibility::AccessibleAction::click));
  EXPECT_TRUE(
      items[1].info.actions.has(accessibility::AccessibleAction::click));
  EXPECT_EQ(items[1].frame, tabs->tab_frame(1));
  EXPECT_TRUE(click.has_value());
  EXPECT_EQ(selected, 1);
  ASSERT_FALSE(disabled.has_value());
  EXPECT_EQ(disabled.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::not_found);
  EXPECT_FALSE(focus.has_value());
}

TEST(TabViewTest, AnEmptyFocusedTabViewDrawsOnlyItsBox) {
  // What is tested: A tab view without tabs, its tab height set to 24
  //   before it is added to a window, with a view of its own beside the
  //   container; focused and recorded.
  // Success criteria: Nothing is selected or focused; the set height stays
  //   (the container begins at 24 + 3); the look draws the box and no tab,
  //   no label and no focus mark.
  // Why it matters: Tab views are often filled after they are shown; an
  //   empty one must draw and take the focus without a tab.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 320, 200}, "tabs");
  ASSERT_TRUE(window.set_control_look("tab view recording").has_value());
  auto empty =
      std::make_unique<widgets::TabView>(gfx::Rect{0, 0, 300, 150}, "tabs");
  empty->set_tab_height(24);
  auto* tabs =
      dynamic_cast<widgets::TabView*>(window.add_child(std::move(empty)));
  (void)tabs->add_child(std::make_unique<View>(gfx::Rect{280, 2, 296, 18},
                                               "extra", follow_left_top,
                                               ViewFlag::will_draw));

  // When
  tabs->make_focus(true);
  seen() = {};
  const gfx::DisplayListRef list = record(*tabs);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(tabs->selection(), -1);
  EXPECT_EQ(tabs->focus_tab(), -1);
  EXPECT_TRUE(tabs->is_focus());
  EXPECT_EQ(tabs->tab_height(), 24);
  EXPECT_EQ(tabs->container_view()->frame().y0, 27);
  EXPECT_EQ(seen().boxes, (std::vector<std::string>{"fancy"}));
  EXPECT_TRUE(seen().tab_borders.empty());
  EXPECT_TRUE(seen().labels.empty());
  EXPECT_FALSE(first_line(*list).has_value());
}

// A view that asks a tab outside any tab view to draw itself into its own
// drawing.
class LoneTabPainter : public View {
 public:
  LoneTabPainter()
      : View({0, 0, 100, 40}, "painter", follow_left_top, ViewFlag::will_draw) {
  }

  void draw(look::DrawContext& context) override {
    tab_.draw_tab(context, bounds(), widgets::TabPosition::any);
    tab_.draw_label(context, bounds());
    tab_.draw_focus_mark(context, bounds());
  }

 private:
  widgets::Tab tab_{std::make_unique<View>("lone", ViewFlag::will_draw)};
};

TEST(TabViewTest, ATabOutsideATabViewDrawsNothing) {
  // What is tested: draw_tab(), draw_label() and draw_focus_mark() of a tab
  //   that belongs to no tab view, called from a view's draw().
  // Success criteria: The view's recording holds no operation of the tab:
  //   no label, no line.
  // Why it matters: A tab takes its look and side from its tab view;
  //   without one it must not draw (nor crash).
  //
  // Given
  register_looks();
  Window window({0, 0, 320, 200}, "tabs");
  ASSERT_TRUE(window.set_control_look("tab view recording").has_value());
  auto* painter = window.add_child(std::make_unique<LoneTabPainter>());
  seen() = {};

  // When
  const gfx::DisplayListRef list = record(*painter);

  // Then
  EXPECT_TRUE(seen().labels.empty());
  EXPECT_TRUE(seen().tab_borders.empty());
  EXPECT_FALSE(first_line(*list).has_value());
}

}  // namespace
