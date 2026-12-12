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
    look::ControlLook::interface_version == 23,
    "ControlLook has a new interface version: add its drawing methods to "
    "EveryAddedLookCall() in ngui/test/LookCalls.h");

/*! A drawing method of a look by name, called on a DrawContext and a
    rectangle in a state. */
struct LookCall {
  const char* name; /*!< The method, or the method and its variant. */
  std::function<void(look::DrawContext&, gfx::Rect&, look::ControlStateFlags)>
      draw;
  /*!< Calls it on \a look of every_look_call() or
       every_added_look_call(). */
};

/*! Every drawing method of Haiku's BControlLook in \a look, the overloads
    of one method in one call, on a rectangle of about 100 x 40. \a look
    must outlive the calls. The methods NewGUI added are in
    every_added_look_call(). */
inline std::vector<LookCall> every_look_call(const look::ControlLook& look) {
  const gfx::Color panel =
      look::Palette::get_default().get(look::ColorRole::panel_background);
  const gfx::Color text =
      look::Palette::get_default().get(look::ColorRole::control_text);
  return {
      {"DrawButtonFrame",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_button_frame(c, r, panel, panel, f);
         look.draw_button_frame(c, r, 3, panel, panel, f);
         look.draw_button_frame(c, r, 1, 2, 3, 4, panel, panel, f);
       }},
      {"DrawButtonBackground",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_button_background(c, r, panel, f);
         look.draw_button_background(c, r, 3, panel, f, look::all_borders,
                                     layout::Orientation::vertical);
         look.draw_button_background(c, r, 1, 2, 3, 4, panel, f);
       }},
      {"DrawMenuBarBackground",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_menu_bar_background(c, r, panel, f);
       }},
      {"DrawMenuFieldFrame",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_menu_field_frame(c, r, panel, panel, f);
         look.draw_menu_field_frame(c, r, 3, panel, panel, f);
         look.draw_menu_field_frame(c, r, 1, 2, 3, 4, panel, panel, f);
       }},
      {"DrawMenuFieldBackground",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_menu_field_background(c, r, panel, true, f);
         look.draw_menu_field_background(c, r, 3, panel, false, f);
         look.draw_menu_field_background(c, r, 1, 2, 3, 4, panel, true, f);
         look.draw_menu_field_background(c, r, panel, f);
       }},
      {"DrawMenuBackground",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_menu_background(c, r, panel, f);
       }},
      {"DrawMenuItemBackground",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_menu_item_background(c, r, panel, f);
       }},
      {"DrawStatusBar",
       [=, &look](look::DrawContext& c, gfx::Rect& r, look::ControlStateFlags) {
         look.draw_status_bar(c, r, panel, text, 40);
       }},
      {"DrawCheckBox",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_check_box(c, r, panel, f);
       }},
      {"DrawRadioButton",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_radio_button(c, r, panel, f);
       }},
      {"DrawScrollBarBackground",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         gfx::Rect second{r.x0, r.y0 + 10, r.x1, r.y1};
         look.draw_scroll_bar_background(c, r, second, panel, f,
                                         layout::Orientation::vertical);
         look.draw_scroll_bar_background(c, r, panel, f,
                                         layout::Orientation::horizontal);
       }},
      {"DrawScrollViewFrame",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_scroll_view_frame(c, r, {86, 0, 100, 26}, {0, 26, 86, 40},
                                     panel, BorderStyle::fancy, f);
         look.draw_scroll_view_frame(c, r, {}, {}, panel, BorderStyle::plain,
                                     f);
       }},
      {"DrawArrowShape",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         for (look::ArrowDirection d :
              {look::ArrowDirection::left, look::ArrowDirection::right,
               look::ArrowDirection::up, look::ArrowDirection::down,
               look::ArrowDirection::left_up, look::ArrowDirection::right_up,
               look::ArrowDirection::right_down,
               look::ArrowDirection::left_down}) {
           gfx::Rect arrow = r;
           look.draw_arrow_shape(c, arrow, panel, d, f);
         }
       }},
      {"DrawSliderBar",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_slider_bar(c, r, panel, text, panel, 0.5f, f,
                              layout::Orientation::horizontal);
         look.draw_slider_bar(c, r, panel, text, f,
                              layout::Orientation::vertical);
       }},
      {"DrawSliderThumb",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_slider_thumb(c, r, panel, f,
                                layout::Orientation::horizontal);
       }},
      {"DrawSliderTriangle",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         gfx::Rect other = r;
         look.draw_slider_triangle(c, r, panel, f,
                                   layout::Orientation::horizontal);
         look.draw_slider_triangle(c, other, panel, text, f,
                                   layout::Orientation::vertical);
       }},
      {"DrawSliderHashMarks",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_slider_hash_marks(c, r, panel, 5, HashMarkLocation::both, f,
                                     layout::Orientation::horizontal);
       }},
      {"DrawTabs",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         for (look::Border side : {look::Border::top, look::Border::bottom,
                                   look::Border::left, look::Border::right}) {
           gfx::Rect frame = r;
           gfx::Rect active = r;
           gfx::Rect inactive = r;
           look.draw_tab_frame(c, frame, panel, f, look::all_borders,
                               BorderStyle::fancy, side);
           look.draw_active_tab(c, active, panel, f, look::all_borders, side, 1,
                                1, 0, 2);
           look.draw_inactive_tab(c, inactive, panel, f, look::all_borders,
                                  side, 0, 1, 0, 2);
         }
       }},
      {"DrawSplitter",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_splitter(c, r, panel, layout::Orientation::vertical, f);
       }},
      {"DrawBorder",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_border(c, r, panel, BorderStyle::fancy, f);
         look.draw_border(c, r, panel, BorderStyle::plain, f);
       }},
      {"DrawRaisedBorder",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_raised_border(c, r, panel, f);
       }},
      {"DrawGroupFrame",
       [=, &look](look::DrawContext& c, gfx::Rect& r, look::ControlStateFlags) {
         look.draw_group_frame(c, r, panel);
       }},
      {"DrawTextControlBorder",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_text_control_border(c, r, panel, f);
       }},
      {"DrawLabel",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_label(c, "Label", r, panel, f);
         look.draw_label(c, "Label", panel, f, {2, 15});
         look.draw_label(c, "Label", 0, r, panel, f);
       }},
      {"DrawButtonWithPopUpBackground",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_button_with_pop_up_background(c, r, panel, f);
         look.draw_button_with_pop_up_background(c, r, 3, panel, f);
         look.draw_button_with_pop_up_background(c, r, 1, 2, 3, 4, panel, f);
       }},
      {"DrawScrollBarButton",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_scroll_bar_button(c, r, panel, text, f,
                                     look::ArrowDirection::up,
                                     layout::Orientation::vertical, true);
       }},
      {"DrawScrollBarThumb",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         for (look::KnobStyle knob :
              {look::KnobStyle::none, look::KnobStyle::dots,
               look::KnobStyle::lines}) {
           gfx::Rect thumb = r;
           look.draw_scroll_bar_thumb(c, thumb, panel, f,
                                      layout::Orientation::vertical, knob);
           thumb = r;
           look.draw_scroll_bar_thumb(c, thumb, panel, f,
                                      layout::Orientation::horizontal, knob);
         }
       }},
      {"DrawScrollBarBorder",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_scroll_bar_border(c, r, panel, f,
                                     layout::Orientation::horizontal);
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
inline std::vector<LookCall> every_added_look_call(
    const look::ControlLook& look) {
  const gfx::Color panel =
      look::Palette::get_default().get(look::ColorRole::panel_background);
  const gfx::Color red{1, 0, 0, 1};
  std::vector<LookCall> calls = {
      {"DrawSwitch",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         gfx::Rect frame{r.x0, r.y0, r.x0 + 54, r.y0 + 24};
         look.draw_switch(c, frame, panel, f);
       }},
      {"DrawStepperButton",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         gfx::Rect up{r.x0, r.y0, r.x0 + 20, r.y0 + 12};
         gfx::Rect down{r.x0, r.y0 + 12, r.x0 + 20, r.y0 + 24};
         look.draw_stepper_button(c, up, panel, f, look::ArrowDirection::up);
         look.draw_stepper_button(c, down, panel, f,
                                  look::ArrowDirection::down);
       }},
      {"DrawTabContentFrame",
       [=, &look](look::DrawContext& c, gfx::Rect& r, look::ControlStateFlags) {
         look.draw_tab_content_frame(c, r, panel, look::all_borders);
       }},
      {"DrawOverlayScrollBar",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         const gfx::Rect bar{r.x0, r.y1 - 16, r.x1, r.y1};
         const gfx::Rect thumb{r.x0 + 20, bar.y0, r.x0 + 60, bar.y1};
         look.draw_overlay_scroll_bar(c, bar, thumb, panel, f,
                                      layout::Orientation::horizontal, 1);
       }},
      {"DrawMenuShadow",
       [&look](look::DrawContext& c, gfx::Rect& r, look::ControlStateFlags) {
         look.draw_menu_shadow(c, r.inset_by_copy(20, 8));
       }},
      {"DrawMenuItemMark",
       [&look](look::DrawContext& c, gfx::Rect& r, look::ControlStateFlags f) {
         look.draw_menu_item_mark(c, {r.x0, r.y0, r.x0 + 26, r.y0 + 24},
                                  {0, 0, 0, 1}, f);
       }},
      {"DrawColumnTitleBackground",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_column_title_background(c, r, panel, f);
       }},
      {"DrawColumnTitleSeparator",
       [=, &look](look::DrawContext& c, gfx::Rect& r, look::ControlStateFlags) {
         look.draw_column_title_separator(c, r, panel, panel,
                                          layout::Orientation::horizontal);
         look.draw_column_title_separator(c, {r.x0 + 40, r.y0, r.x0 + 41, r.y1},
                                          panel, panel,
                                          layout::Orientation::vertical);
       }},
      {"DrawSortIndicator",
       [=, &look](look::DrawContext& c, gfx::Rect& r, look::ControlStateFlags) {
         look.draw_sort_indicator(c, {r.x0, r.y0, r.x0 + 7, r.y0 + 4.5f}, panel,
                                  true, true);
         look.draw_sort_indicator(c, {r.x0 + 20, r.y0, r.x0 + 27, r.y0 + 4.5f},
                                  panel, false, true);
       }},
      {"DrawDisclosure",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_disclosure(c, {r.x0, r.y0, r.x0 + 14, r.y0 + 14}, panel,
                              false, f);
       }},
      {"DrawDisclosure expanded",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_disclosure(c, {r.x0, r.y0, r.x0 + 14, r.y0 + 14}, panel,
                              true, f);
       }},
      {"DrawListRowBackground",
       [=, &look](look::DrawContext& c, gfx::Rect& r,
                  look::ControlStateFlags f) {
         look.draw_list_row_background(c, {r.x0, r.y0, r.x1, r.y0 + 24}, panel,
                                       f);
       }},
  };
  static const char* const row_names[] = {
      "DrawListRow List", "DrawListRow Outline", "DrawListRow Columns",
      "DrawListRow SidebarList", "DrawListRow SidebarOutline"};
  static const char* const latch_names[] = {
      "DrawListLatch List", "DrawListLatch Outline", "DrawListLatch Columns",
      "DrawListLatch SidebarList", "DrawListLatch SidebarOutline"};
  const look::ListKind kinds[] = {
      look::ListKind::list, look::ListKind::outline, look::ListKind::columns,
      look::ListKind::sidebar_list, look::ListKind::sidebar_outline};
  for (std::size_t i = 0; i < std::size(kinds); i++) {
    const look::ListKind kind = kinds[i];
    calls.push_back(
        {row_names[i], [=, &look](look::DrawContext& c, gfx::Rect& r,
                                  look::ControlStateFlags f) {
           look.draw_list_row(c, {r.x0, r.y0, r.x1, r.y0 + 24}, panel, f, kind);
         }});
    calls.push_back(
        {latch_names[i], [=, &look](look::DrawContext& c, gfx::Rect& r,
                                    look::ControlStateFlags f) {
           look.draw_list_latch(c, {r.x0, r.y0, r.x0 + 14, r.y0 + 14}, panel,
                                true, f, kind);
         }});
  }
  static const char* const well_names[] = {"DrawColorWell Default",
                                           "DrawColorWell Minimal",
                                           "DrawColorWell Expanded"};
  const look::ColorWellStyle styles[] = {look::ColorWellStyle::standard,
                                         look::ColorWellStyle::minimal,
                                         look::ColorWellStyle::expanded};
  for (std::size_t i = 0; i < std::size(styles); i++) {
    const look::ColorWellStyle style = styles[i];
    calls.push_back(
        {well_names[i], [=, &look](look::DrawContext& c, gfx::Rect& r,
                                   look::ControlStateFlags f) {
           const gfx::Size size = look.color_well_size(c.text, style);
           look.draw_color_well(c, {r.x0, r.y0, r.x0 + size.w, r.y0 + size.h},
                                panel, red, style, f);
         }});
  }
  return calls;
}

/*! No flags and every state that changes the drawing: disabled, activated,
    focused, default button, hover, partially activated, and a mix. */
inline std::vector<look::ControlStateFlags> look_states() {
  return {{},
          look::ControlState::disabled,
          look::ControlState::activated,
          look::ControlState::focused | look::ControlState::is_control,
          look::ControlState::default_button,
          look::ControlState::hover | look::ControlState::flat,
          look::ControlState::partially_activated,
          look::ControlState::disabled | look::ControlState::activated |
              look::ControlState::default_button};
}

}  // namespace ngui::test
