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
// version adds methods at the end (rule L8): add them to EveryAddedLookCall()
// and raise the number here, so that the tests of every look reach them.
static_assert(
    ControlLook::kInterfaceVersion == 23,
    "ControlLook has a new interface version: add its drawing methods to "
    "EveryAddedLookCall() in ngui/test/LookCalls.h");

/*! A drawing method of a look by name, called on a DrawContext and a
    rectangle in a state. */
struct LookCall {
  const char* name; /*!< The method, or the method and its variant. */
  std::function<void(DrawContext&, gfx::Rect&, ControlStateFlags)> draw;
  /*!< Calls it on \a look of EveryLookCall() or
       EveryAddedLookCall(). */
};

/*! Every drawing method of Haiku's BControlLook in \a look, the overloads
    of one method in one call, on a rectangle of about 100 x 40. \a look
    must outlive the calls. The methods NewGUI added are in
    EveryAddedLookCall(). */
inline std::vector<LookCall> EveryLookCall(const ControlLook& look) {
  const gfx::Color kPanel =
      Palette::Default().Get(BColorWhich::PanelBackground);
  const gfx::Color text = Palette::Default().Get(BColorWhich::ControlText);
  return {
      {"DrawButtonFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawButtonFrame(c, r, kPanel, kPanel, f);
         look.DrawButtonFrame(c, r, 3, kPanel, kPanel, f);
         look.DrawButtonFrame(c, r, 1, 2, 3, 4, kPanel, kPanel, f);
       }},
      {"DrawButtonBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawButtonBackground(c, r, kPanel, f);
         look.DrawButtonBackground(c, r, 3, kPanel, f, kAllBorders,
                                   BOrientation::Vertical);
         look.DrawButtonBackground(c, r, 1, 2, 3, 4, kPanel, f);
       }},
      {"DrawMenuBarBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuBarBackground(c, r, kPanel, f);
       }},
      {"DrawMenuFieldFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuFieldFrame(c, r, kPanel, kPanel, f);
         look.DrawMenuFieldFrame(c, r, 3, kPanel, kPanel, f);
         look.DrawMenuFieldFrame(c, r, 1, 2, 3, 4, kPanel, kPanel, f);
       }},
      {"DrawMenuFieldBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuFieldBackground(c, r, kPanel, true, f);
         look.DrawMenuFieldBackground(c, r, 3, kPanel, false, f);
         look.DrawMenuFieldBackground(c, r, 1, 2, 3, 4, kPanel, true, f);
         look.DrawMenuFieldBackground(c, r, kPanel, f);
       }},
      {"DrawMenuBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuBackground(c, r, kPanel, f);
       }},
      {"DrawMenuItemBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawMenuItemBackground(c, r, kPanel, f);
       }},
      {"DrawStatusBar",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawStatusBar(c, r, kPanel, text, 40);
       }},
      {"DrawCheckBox",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawCheckBox(c, r, kPanel, f);
       }},
      {"DrawRadioButton",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawRadioButton(c, r, kPanel, f);
       }},
      {"DrawScrollBarBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         gfx::Rect second{r.x0, r.y0 + 10, r.x1, r.y1};
         look.DrawScrollBarBackground(c, r, second, kPanel, f,
                                      BOrientation::Vertical);
         look.DrawScrollBarBackground(c, r, kPanel, f,
                                      BOrientation::Horizontal);
       }},
      {"DrawScrollViewFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawScrollViewFrame(c, r, {86, 0, 100, 26}, {0, 26, 86, 40},
                                  kPanel, BBorderStyle::Fancy, f);
         look.DrawScrollViewFrame(c, r, {}, {}, kPanel, BBorderStyle::Plain, f);
       }},
      {"DrawArrowShape",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         for (ArrowDirection d :
              {ArrowDirection::Left, ArrowDirection::Right, ArrowDirection::Up,
               ArrowDirection::Down, ArrowDirection::LeftUp,
               ArrowDirection::RightUp, ArrowDirection::RightDown,
               ArrowDirection::LeftDown}) {
           gfx::Rect arrow = r;
           look.DrawArrowShape(c, arrow, kPanel, d, f);
         }
       }},
      {"DrawSliderBar",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawSliderBar(c, r, kPanel, text, kPanel, 0.5f, f,
                            BOrientation::Horizontal);
         look.DrawSliderBar(c, r, kPanel, text, f, BOrientation::Vertical);
       }},
      {"DrawSliderThumb",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawSliderThumb(c, r, kPanel, f, BOrientation::Horizontal);
       }},
      {"DrawSliderTriangle",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         gfx::Rect other = r;
         look.DrawSliderTriangle(c, r, kPanel, f, BOrientation::Horizontal);
         look.DrawSliderTriangle(c, other, kPanel, text, f,
                                 BOrientation::Vertical);
       }},
      {"DrawSliderHashMarks",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawSliderHashMarks(c, r, kPanel, 5, BHashMarkLocation::Both, f,
                                  BOrientation::Horizontal);
       }},
      {"DrawTabs",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         for (Border side :
              {Border::Top, Border::Bottom, Border::Left, Border::Right}) {
           gfx::Rect frame = r;
           gfx::Rect active = r;
           gfx::Rect inactive = r;
           look.DrawTabFrame(c, frame, kPanel, f, kAllBorders,
                             BBorderStyle::Fancy, side);
           look.DrawActiveTab(c, active, kPanel, f, kAllBorders, side, 1, 1, 0,
                              2);
           look.DrawInactiveTab(c, inactive, kPanel, f, kAllBorders, side, 0, 1,
                                0, 2);
         }
       }},
      {"DrawSplitter",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawSplitter(c, r, kPanel, BOrientation::Vertical, f);
       }},
      {"DrawBorder",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawBorder(c, r, kPanel, BBorderStyle::Fancy, f);
         look.DrawBorder(c, r, kPanel, BBorderStyle::Plain, f);
       }},
      {"DrawRaisedBorder",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawRaisedBorder(c, r, kPanel, f);
       }},
      {"DrawGroupFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawGroupFrame(c, r, kPanel);
       }},
      {"DrawTextControlBorder",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawTextControlBorder(c, r, kPanel, f);
       }},
      {"DrawLabel",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawLabel(c, "Label", r, kPanel, f);
         look.DrawLabel(c, "Label", kPanel, f, {2, 15});
         look.DrawLabel(c, "Label", 0, r, kPanel, f);
       }},
      {"DrawButtonWithPopUpBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawButtonWithPopUpBackground(c, r, kPanel, f);
         look.DrawButtonWithPopUpBackground(c, r, 3, kPanel, f);
         look.DrawButtonWithPopUpBackground(c, r, 1, 2, 3, 4, kPanel, f);
       }},
      {"DrawScrollBarButton",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawScrollBarButton(c, r, kPanel, text, f, ArrowDirection::Up,
                                  BOrientation::Vertical, true);
       }},
      {"DrawScrollBarThumb",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         for (KnobStyle knob :
              {KnobStyle::None, KnobStyle::Dots, KnobStyle::Lines}) {
           gfx::Rect thumb = r;
           look.DrawScrollBarThumb(c, thumb, kPanel, f, BOrientation::Vertical,
                                   knob);
           thumb = r;
           look.DrawScrollBarThumb(c, thumb, kPanel, f,
                                   BOrientation::Horizontal, knob);
         }
       }},
      {"DrawScrollBarBorder",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawScrollBarBorder(c, r, kPanel, f, BOrientation::Horizontal);
       }},
  };
}

/*! The drawing methods NewGUI added to Haiku's interface (switch, stepper,
    the tab view's pages, scroll bars over the content, the menu's shadow and
    check mark, column titles and sort indicator, latches, list rows, the
    color well), one entry per method and per variant that draws a different
    shape (each kind of list, each style of color well, a latch open and
    closed), on a rectangle of about 100 x 40. \a look must outlive the
    calls. Together with EveryLookCall() every drawing method of ControlLook
    up to its interface version 23. */
inline std::vector<LookCall> EveryAddedLookCall(const ControlLook& look) {
  const gfx::Color kPanel =
      Palette::Default().Get(BColorWhich::PanelBackground);
  const gfx::Color red{1, 0, 0, 1};
  std::vector<LookCall> calls = {
      {"DrawSwitch",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         gfx::Rect frame{r.x0, r.y0, r.x0 + 54, r.y0 + 24};
         look.DrawSwitch(c, frame, kPanel, f);
       }},
      {"DrawStepperButton",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         gfx::Rect up{r.x0, r.y0, r.x0 + 20, r.y0 + 12};
         gfx::Rect down{r.x0, r.y0 + 12, r.x0 + 20, r.y0 + 24};
         look.DrawStepperButton(c, up, kPanel, f, ArrowDirection::Up);
         look.DrawStepperButton(c, down, kPanel, f, ArrowDirection::Down);
       }},
      {"DrawTabContentFrame",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawTabContentFrame(c, r, kPanel, kAllBorders);
       }},
      {"DrawOverlayScrollBar",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         const gfx::Rect bar{r.x0, r.y1 - 16, r.x1, r.y1};
         const gfx::Rect thumb{r.x0 + 20, bar.y0, r.x0 + 60, bar.y1};
         look.DrawOverlayScrollBar(c, bar, thumb, kPanel, f,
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
         look.DrawColumnTitleBackground(c, r, kPanel, f);
       }},
      {"DrawColumnTitleSeparator",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawColumnTitleSeparator(c, r, kPanel, kPanel,
                                       BOrientation::Horizontal);
         look.DrawColumnTitleSeparator(c, {r.x0 + 40, r.y0, r.x0 + 41, r.y1},
                                       kPanel, kPanel, BOrientation::Vertical);
       }},
      {"DrawSortIndicator",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags) {
         look.DrawSortIndicator(c, {r.x0, r.y0, r.x0 + 7, r.y0 + 4.5f}, kPanel,
                                true, true);
         look.DrawSortIndicator(c, {r.x0 + 20, r.y0, r.x0 + 27, r.y0 + 4.5f},
                                kPanel, false, true);
       }},
      {"DrawDisclosure",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawDisclosure(c, {r.x0, r.y0, r.x0 + 14, r.y0 + 14}, kPanel,
                             false, f);
       }},
      {"DrawDisclosure expanded",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawDisclosure(c, {r.x0, r.y0, r.x0 + 14, r.y0 + 14}, kPanel,
                             true, f);
       }},
      {"DrawListRowBackground",
       [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
         look.DrawListRowBackground(c, {r.x0, r.y0, r.x1, r.y0 + 24}, kPanel,
                                    f);
       }},
  };
  static const char* const kRowNames[] = {
      "DrawListRow List", "DrawListRow Outline", "DrawListRow Columns",
      "DrawListRow SidebarList", "DrawListRow SidebarOutline"};
  static const char* const kLatchNames[] = {
      "DrawListLatch List", "DrawListLatch Outline", "DrawListLatch Columns",
      "DrawListLatch SidebarList", "DrawListLatch SidebarOutline"};
  const ListKind kinds[] = {ListKind::List, ListKind::Outline,
                            ListKind::Columns, ListKind::SidebarList,
                            ListKind::SidebarOutline};
  for (std::size_t i = 0; i < std::size(kinds); i++) {
    const ListKind kind = kinds[i];
    calls.push_back(
        {kRowNames[i],
         [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
           look.DrawListRow(c, {r.x0, r.y0, r.x1, r.y0 + 24}, kPanel, f, kind);
         }});
    calls.push_back({kLatchNames[i], [=, &look](DrawContext& c, gfx::Rect& r,
                                                ControlStateFlags f) {
                       look.DrawListLatch(c, {r.x0, r.y0, r.x0 + 14, r.y0 + 14},
                                          kPanel, true, f, kind);
                     }});
  }
  static const char* const kWellNames[] = {"DrawColorWell Default",
                                           "DrawColorWell Minimal",
                                           "DrawColorWell Expanded"};
  const ColorWellStyle styles[] = {ColorWellStyle::Default,
                                   ColorWellStyle::Minimal,
                                   ColorWellStyle::Expanded};
  for (std::size_t i = 0; i < std::size(styles); i++) {
    const ColorWellStyle style = styles[i];
    calls.push_back(
        {kWellNames[i],
         [=, &look](DrawContext& c, gfx::Rect& r, ControlStateFlags f) {
           const gfx::Size size = look.ColorWellSize(c.text, style);
           look.DrawColorWell(c, {r.x0, r.y0, r.x0 + size.w, r.y0 + size.h},
                              kPanel, red, style, f);
         }});
  }
  return calls;
}

/*! No flags and every state that changes the drawing: disabled, activated,
    focused, default button, hover, partially activated, and a mix. */
inline std::vector<ControlStateFlags> LookStates() {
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
