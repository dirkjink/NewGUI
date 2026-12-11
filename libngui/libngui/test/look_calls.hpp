/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Every drawing method of a ControlLook and the states that change the
// drawing, for the tests of the looks: NewGUI's and those of looks outside
// it (the test kit, ngui::testkit).

#include <cstddef>
#include <functional>
#include <iterator>
#include <vector>

#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>

namespace ngui::test {

// The lists below cover ControlLook up to this interface version. A new
// version adds methods at the end (rule L8): add them to
// every_added_look_call() and raise the number here, so that the tests of every
// look reach them.
static_assert(
    ControlLook::kInterfaceVersion == 23,
    "ControlLook has a new interface version: add its drawing methods to "
    "EveryAddedLookCall() in ngui/test/LookCalls.h");

/*! A drawing method of a look by name, called on a DrawContext and a
    rectangle in a state. */
struct LookCall {
  const char* name; /*!< The method, or the method and its variant. */
  std::function<void(DrawContext&, gfx::Rect&, ControlStateFlags)> draw;
  /*!< Calls it on \a look of every_look_call() or
       every_added_look_call(). */
};

/*! Every drawing method of Haiku's BControlLook in \a look, the overloads
    of one method in one call, on a rectangle of about 100 x 40. \a look
    must outlive the calls. The methods NewGUI added are in
    every_added_look_call(). */
inline std::vector<LookCall> every_look_call(const ControlLook& look) {
  const gfx::Color panel = Palette::Default().Get(BColorWhich::PanelBackground);
  const gfx::Color text = Palette::Default().Get(BColorWhich::ControlText);
  return {
      {"DrawButtonFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawButtonFrame(c, r, panel, panel, f);
         look.DrawButtonFrame(c, r, 3, panel, panel, f);
         look.DrawButtonFrame(c, r, 1, 2, 3, 4, panel, panel, f);
       }},
      {"DrawButtonBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawButtonBackground(c, r, panel, f);
         look.DrawButtonBackground(c, r, 3, panel, f, kAllBorders,
                                   BOrientation::Vertical);
         look.DrawButtonBackground(c, r, 1, 2, 3, 4, panel, f);
       }},
      {"DrawMenuBarBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuBarBackground(c, r, panel, f);
       }},
      {"DrawMenuFieldFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuFieldFrame(c, r, panel, panel, f);
         look.DrawMenuFieldFrame(c, r, 3, panel, panel, f);
         look.DrawMenuFieldFrame(c, r, 1, 2, 3, 4, panel, panel, f);
       }},
      {"DrawMenuFieldBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuFieldBackground(c, r, panel, true, f);
         look.DrawMenuFieldBackground(c, r, 3, panel, false, f);
         look.DrawMenuFieldBackground(c, r, 1, 2, 3, 4, panel, true, f);
         look.DrawMenuFieldBackground(c, r, panel, f);
       }},
      {"DrawMenuBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuBackground(c, r, panel, f);
       }},
      {"DrawMenuItemBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuItemBackground(c, r, panel, f);
       }},
      {"DrawStatusBar",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawStatusBar(c, r, panel, text, 40);
       }},
      {"DrawCheckBox",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawCheckBox(c, r, panel, f);
       }},
      {"DrawRadioButton",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawRadioButton(c, r, panel, f);
       }},
      {"DrawScrollBarBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         gfx::Rect second{r.x0, r.y0 + 10, r.x1, r.y1};
         look.DrawScrollBarBackground(c, r, second, panel, f,
                                      BOrientation::Vertical);
         look.DrawScrollBarBackground(c, r, panel, f, BOrientation::Horizontal);
       }},
      {"DrawScrollViewFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawScrollViewFrame(c, r, {86, 0, 100, 26}, {0, 26, 86, 40},
                                  panel, BBorderStyle::Fancy, f);
         look.DrawScrollViewFrame(c, r, {}, {}, panel, BBorderStyle::Plain, f);
       }},
      {"DrawArrowShape",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         for (ArrowDirection d :
              {ArrowDirection::Left, ArrowDirection::Right, ArrowDirection::Up,
               ArrowDirection::Down, ArrowDirection::LeftUp,
               ArrowDirection::RightUp, ArrowDirection::RightDown,
               ArrowDirection::LeftDown}) {
           gfx::Rect arrow = r;
           look.DrawArrowShape(c, arrow, panel, d, f);
         }
       }},
      {"DrawSliderBar",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawSliderBar(c, r, panel, text, panel, 0.5f, f,
                            BOrientation::Horizontal);
         look.DrawSliderBar(c, r, panel, text, f, BOrientation::Vertical);
       }},
      {"DrawSliderThumb",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawSliderThumb(c, r, panel, f, BOrientation::Horizontal);
       }},
      {"DrawSliderTriangle",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         gfx::Rect other = r;
         look.DrawSliderTriangle(c, r, panel, f, BOrientation::Horizontal);
         look.DrawSliderTriangle(c, other, panel, text, f,
                                 BOrientation::Vertical);
       }},
      {"DrawSliderHashMarks",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawSliderHashMarks(c, r, panel, 5, BHashMarkLocation::Both, f,
                                  BOrientation::Horizontal);
       }},
      {"DrawTabs",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         for (Border side :
              {Border::Top, Border::Bottom, Border::Left, Border::Right}) {
           gfx::Rect frame = r;
           gfx::Rect active = r;
           gfx::Rect inactive = r;
           look.DrawTabFrame(c, frame, panel, f, kAllBorders,
                             BBorderStyle::Fancy, side);
           look.DrawActiveTab(c, active, panel, f, kAllBorders, side, 1, 1, 0,
                              2);
           look.DrawInactiveTab(c, inactive, panel, f, kAllBorders, side, 0, 1,
                                0, 2);
         }
       }},
      {"DrawSplitter",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawSplitter(c, r, panel, BOrientation::Vertical, f);
       }},
      {"DrawBorder",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawBorder(c, r, panel, BBorderStyle::Fancy, f);
         look.DrawBorder(c, r, panel, BBorderStyle::Plain, f);
       }},
      {"DrawRaisedBorder",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawRaisedBorder(c, r, panel, f);
       }},
      {"DrawGroupFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawGroupFrame(c, r, panel);
       }},
      {"DrawTextControlBorder",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawTextControlBorder(c, r, panel, f);
       }},
      {"DrawLabel",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawLabel(c, "Label", r, panel, f);
         look.DrawLabel(c, "Label", panel, f, {2, 15});
         look.DrawLabel(c, "Label", 0, r, panel, f);
       }},
      {"DrawButtonWithPopUpBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawButtonWithPopUpBackground(c, r, panel, f);
         look.DrawButtonWithPopUpBackground(c, r, 3, panel, f);
         look.DrawButtonWithPopUpBackground(c, r, 1, 2, 3, 4, panel, f);
       }},
      {"DrawScrollBarButton",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawScrollBarButton(c, r, panel, text, f, ArrowDirection::Up,
                                  BOrientation::Vertical, true);
       }},
      {"DrawScrollBarThumb",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         for (KnobStyle knob :
              {KnobStyle::None, KnobStyle::Dots, KnobStyle::Lines}) {
           gfx::Rect thumb = r;
           look.DrawScrollBarThumb(c, thumb, panel, f, BOrientation::Vertical,
                                   knob);
           thumb = r;
           look.DrawScrollBarThumb(c, thumb, panel, f, BOrientation::Horizontal,
                                   knob);
         }
       }},
      {"DrawScrollBarBorder",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawScrollBarBorder(c, r, panel, f, BOrientation::Horizontal);
       }},
  };
}

/*! The drawing methods NewGUI added to Haiku's interface (switch, stepper,
    the tab view's pages, scroll bars over the content, the menu's shadow and
    check mark, column titles and sort indicator, latches, list rows, the
    color well), one entry per method and per variant that draws a different
    shape (each kind of list, each style of color well, a latch open and
    closed), on a rectangle of about 100 x 40. \a look must outlive the
    calls. Together with every_look_call() every drawing method of ControlLook
    up to its interface version 23. */
inline std::vector<LookCall> every_added_look_call(const ControlLook& look) {
  const gfx::Color panel = Palette::Default().Get(BColorWhich::PanelBackground);
  const gfx::Color red{1, 0, 0, 1};
  std::vector<LookCall> calls = {
      {"DrawSwitch",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         gfx::Rect frame{r.x0, r.y0, r.x0 + 54, r.y0 + 24};
         look.DrawSwitch(c, frame, panel, f);
       }},
      {"DrawStepperButton",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         gfx::Rect up{r.x0, r.y0, r.x0 + 20, r.y0 + 12};
         gfx::Rect down{r.x0, r.y0 + 12, r.x0 + 20, r.y0 + 24};
         look.DrawStepperButton(c, up, panel, f, ArrowDirection::Up);
         look.DrawStepperButton(c, down, panel, f, ArrowDirection::Down);
       }},
      {"DrawTabContentFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawTabContentFrame(c, r, panel, kAllBorders);
       }},
      {"DrawOverlayScrollBar",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         const gfx::Rect bar{r.x0, r.y1 - 16, r.x1, r.y1};
         const gfx::Rect thumb{r.x0 + 20, bar.y0, r.x0 + 60, bar.y1};
         look.DrawOverlayScrollBar(c, bar, thumb, panel, f,
                                   BOrientation::Horizontal, 1);
       }},
      {"DrawMenuShadow",
       [&look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawMenuShadow(c, r.InsetByCopy(20, 8));
       }},
      {"DrawMenuItemMark",
       [&look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuItemMark(c, {r.x0, r.y0, r.x0 + 26, r.y0 + 24},
                               {0, 0, 0, 1}, f);
       }},
      {"DrawColumnTitleBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawColumnTitleBackground(c, r, panel, f);
       }},
      {"DrawColumnTitleSeparator",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawColumnTitleSeparator(c, r, panel, panel,
                                       BOrientation::Horizontal);
         look.DrawColumnTitleSeparator(c, {r.x0 + 40, r.y0, r.x0 + 41, r.y1},
                                       panel, panel, BOrientation::Vertical);
       }},
      {"DrawSortIndicator",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawSortIndicator(c, {r.x0, r.y0, r.x0 + 7, r.y0 + 4.5f}, panel,
                                true, true);
         look.DrawSortIndicator(c, {r.x0 + 20, r.y0, r.x0 + 27, r.y0 + 4.5f},
                                panel, false, true);
       }},
      {"DrawDisclosure",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawDisclosure(c, {r.x0, r.y0, r.x0 + 14, r.y0 + 14}, panel,
                             false, f);
       }},
      {"DrawDisclosure expanded",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawDisclosure(c, {r.x0, r.y0, r.x0 + 14, r.y0 + 14}, panel, true,
                             f);
       }},
      {"DrawListRowBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawListRowBackground(c, {r.x0, r.y0, r.x1, r.y0 + 24}, panel, f);
       }},
  };
  static const char* const row_names[] = {
      "DrawListRow List", "DrawListRow Outline", "DrawListRow Columns",
      "DrawListRow SidebarList", "DrawListRow SidebarOutline"};
  static const char* const latch_names[] = {
      "DrawListLatch List", "DrawListLatch Outline", "DrawListLatch Columns",
      "DrawListLatch SidebarList", "DrawListLatch SidebarOutline"};
  const ListKind kinds[] = {ListKind::List, ListKind::Outline,
                            ListKind::Columns, ListKind::SidebarList,
                            ListKind::SidebarOutline};
  for (std::size_t i = 0; i < std::size(kinds); i++) {
    const ListKind kind = kinds[i];
    calls.push_back(
        {row_names[i],
         [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
           look.DrawListRow(c, {r.x0, r.y0, r.x1, r.y0 + 24}, panel, f, kind);
         }});
    calls.push_back({latch_names[i], [=, &look](DrawContext& c, gfx::Rect& r,
                                                ControlStateFlags f) {
                       look.DrawListLatch(c, {r.x0, r.y0, r.x0 + 14, r.y0 + 14},
                                          panel, true, f, kind);
                     }});
  }
  static const char* const well_names[] = {"DrawColorWell Default",
                                           "DrawColorWell Minimal",
                                           "DrawColorWell Expanded"};
  const ColorWellStyle styles[] = {ColorWellStyle::Default,
                                   ColorWellStyle::Minimal,
                                   ColorWellStyle::Expanded};
  for (std::size_t i = 0; i < std::size(styles); i++) {
    const ColorWellStyle style = styles[i];
    calls.push_back(
        {well_names[i],
         [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
           const gfx::Size size = look.ColorWellSize(c.text, style);
           look.DrawColorWell(c, {r.x0, r.y0, r.x0 + size.w, r.y0 + size.h},
                              panel, red, style, f);
         }});
  }
  return calls;
}

/*! No flags and every state that changes the drawing: disabled, activated,
    focused, default button, hover, partially activated, and a mix. */
inline std::vector<ControlStateFlags> look_states() {
  return {{},
          ControlState::Disabled,
          ControlState::Activated,
          ControlState::Focused | ControlState::IsControl,
          ControlState::DefaultButton,
          ControlState::Hover | ControlState::Flat,
          ControlState::PartiallyActivated,
          ControlState::Disabled | ControlState::Activated |
              ControlState::DefaultButton};
}

}  // namespace ngui::test
