// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief The drawing methods of a look by name, for tests across looks.

// Every drawing method of a ControlLook and the states that change the
// drawing, for the tests of the looks: NewGUI's and those of looks outside
// it (the test kit, ngui::testkit).

#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>

#include <array>
#include <cstddef>
#include <functional>
#include <iterator>
#include <vector>

namespace ngui::test {

// The lists below cover ControlLook up to this interface version. A new
// version adds methods at the end (rule L8): add them to
// every_added_look_call() and raise the number here, so that the tests of every
// look reach them.
static_assert(
    look::ControlLook::interface_version == 29,
    "ControlLook has a new interface version: add its drawing methods to "
    "every_added_look_call() in libngui/test/look_calls.hpp");

/// A drawing method of a look by name, called on a DrawContext and a rectangle
/// in a state.
struct LookCall {
  const char* name;  ///< The method, or the method and its variant.
  /// Calls it on \a look of every_look_call() or every_added_look_call().
  std::function<void(look::DrawContext&, gfx::Rect&, look::ControlStateFlags)>
      draw;
};

/// Every drawing method of Haiku's BControlLook in \a look, the overloads of
/// one method in one call, on a rectangle of about 100 x 40. \a look must
/// outlive the calls. The methods NewGUI added are in every_added_look_call().
/// \param look The look whose methods the calls draw with; kept by reference.
/// \return One LookCall per method of Haiku's BControlLook, named after it.
[[nodiscard]] inline std::vector<LookCall> every_look_call(
    const look::ControlLook& look) {
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const gfx::Color text =
      look::Palette::light().get(look::ColorRole::control_text);
  return {
      {.name = "DrawButtonFrame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_button_frame(c, r, panel, panel, f);
             look.draw_button_frame(c, r, 3, panel, panel, f);
             look.draw_button_frame(c, r, 1, 2, 3, 4, panel, panel, f);
           }},
      {.name = "DrawButtonBackground",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_button_background(c, r, panel, f);
             look.draw_button_background(c, r, 3, panel, f, look::all_borders,
                                         layout::Orientation::vertical);
             look.draw_button_background(c, r, 1, 2, 3, 4, panel, f);
           }},
      {.name = "DrawMenuBarBackground",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_menu_bar_background(c, r, panel, f);
           }},
      {.name = "DrawMenuFieldFrame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_menu_field_frame(c, r, panel, panel, f);
             look.draw_menu_field_frame(c, r, 3, panel, panel, f);
             look.draw_menu_field_frame(c, r, 1, 2, 3, 4, panel, panel, f);
           }},
      {.name = "DrawMenuFieldBackground",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_menu_field_background(c, r, panel, true, f);
             look.draw_menu_field_background(c, r, 3, panel, false, f);
             look.draw_menu_field_background(c, r, 1, 2, 3, 4, panel, true, f);
             look.draw_menu_field_background(c, r, panel, f);
           }},
      {.name = "DrawMenuBackground",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_menu_background(c, r, panel, f);
           }},
      {.name = "DrawMenuItemBackground",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_menu_item_background(c, r, panel, f);
           }},
      {.name = "DrawStatusBar",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags) {
             look.draw_status_bar(c, r, panel, text, 40);
           }},
      {.name = "DrawCheckBox",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_check_box(c, r, panel, f);
           }},
      {.name = "DrawRadioButton",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_radio_button(c, r, panel, f);
           }},
      {.name = "DrawScrollBarBackground",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             gfx::Rect second{r.x0, r.y0 + 10, r.x1, r.y1};
             look.draw_scroll_bar_background(c, r, second, panel, f,
                                             layout::Orientation::vertical);
             look.draw_scroll_bar_background(c, r, panel, f,
                                             layout::Orientation::horizontal);
           }},
      {.name = "DrawScrollViewFrame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_scroll_view_frame(c, r, {86, 0, 100, 26},
                                         {0, 26, 86, 40}, panel,
                                         BorderStyle::fancy, f);
             look.draw_scroll_view_frame(c, r, {}, {}, panel,
                                         BorderStyle::plain, f);
           }},
      {.name = "DrawArrowShape",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             for (const look::ArrowDirection d :
                  {look::ArrowDirection::left, look::ArrowDirection::right,
                   look::ArrowDirection::up, look::ArrowDirection::down,
                   look::ArrowDirection::left_up,
                   look::ArrowDirection::right_up,
                   look::ArrowDirection::right_down,
                   look::ArrowDirection::left_down}) {
               gfx::Rect arrow = r;
               look.draw_arrow_shape(c, arrow, panel, d, f);
             }
           }},
      {.name = "DrawSliderBar",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_slider_bar(c, r, panel, text, panel, 0.5F, f,
                                  layout::Orientation::horizontal);
             look.draw_slider_bar(c, r, panel, text, f,
                                  layout::Orientation::vertical);
           }},
      {.name = "DrawSliderThumb",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_slider_thumb(c, r, panel, f,
                                    layout::Orientation::horizontal);
           }},
      {.name = "DrawSliderTriangle",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             gfx::Rect other = r;
             look.draw_slider_triangle(c, r, panel, f,
                                       layout::Orientation::horizontal);
             look.draw_slider_triangle(c, other, panel, text, f,
                                       layout::Orientation::vertical);
           }},
      {.name = "DrawSliderHashMarks",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_slider_hash_marks(c, r, panel, 5, HashMarkLocation::both,
                                         f, layout::Orientation::horizontal);
           }},
      {.name = "DrawTabs",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             for (const look::Border side :
                  {look::Border::top, look::Border::bottom, look::Border::left,
                   look::Border::right}) {
               gfx::Rect frame = r;
               gfx::Rect active = r;
               gfx::Rect inactive = r;
               look.draw_tab_frame(c, frame, panel, f, look::all_borders,
                                   BorderStyle::fancy, side);
               look.draw_active_tab(c, active, panel, f, look::all_borders,
                                    side, 1, 1, 0, 2);
               look.draw_inactive_tab(c, inactive, panel, f, look::all_borders,
                                      side, 0, 1, 0, 2);
             }
           }},
      {.name = "DrawSplitter",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_splitter(c, r, panel, layout::Orientation::vertical, f);
           }},
      {.name = "DrawBorder",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_border(c, r, panel, BorderStyle::fancy, f);
             look.draw_border(c, r, panel, BorderStyle::plain, f);
           }},
      {.name = "DrawRaisedBorder",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_raised_border(c, r, panel, f);
           }},
      {.name = "DrawGroupFrame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags) {
             look.draw_group_frame(c, r, panel);
           }},
      {.name = "DrawTextControlBorder",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_text_control_border(c, r, panel, f);
           }},
      {.name = "DrawLabel",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_label(c, "Label", r, panel, f);
             look.draw_label(c, "Label", panel, f, {2, 15});
             look.draw_label(c, "Label", 0, r, panel, f);
           }},
      {.name = "DrawButtonWithPopUpBackground",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_button_with_pop_up_background(c, r, panel, f);
             look.draw_button_with_pop_up_background(c, r, 3, panel, f);
             look.draw_button_with_pop_up_background(c, r, 1, 2, 3, 4, panel,
                                                     f);
           }},
      {.name = "DrawScrollBarButton",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_scroll_bar_button(c, r, panel, text, f,
                                         look::ArrowDirection::up,
                                         layout::Orientation::vertical, true);
           }},
      {.name = "DrawScrollBarThumb",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             for (const look::KnobStyle knob :
                  {look::KnobStyle::none, look::KnobStyle::dots,
                   look::KnobStyle::lines}) {
               gfx::Rect thumb = r;
               look.draw_scroll_bar_thumb(c, thumb, panel, f,
                                          layout::Orientation::vertical, knob);
               thumb = r;
               look.draw_scroll_bar_thumb(
                   c, thumb, panel, f, layout::Orientation::horizontal, knob);
             }
           }},
      {.name = "DrawScrollBarBorder",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_scroll_bar_border(c, r, panel, f,
                                         layout::Orientation::horizontal);
           }},
  };
}

/// The drawing methods NewGUI added to Haiku's interface (switch, stepper, the
/// tab view's pages, scroll bars over the content, the menu's shadow and check
/// mark, column titles and sort indicator, latches, list rows, the color well),
/// one entry per method and per variant that draws a different shape (each kind
/// of list, each style of color well, a latch open and closed), on a rectangle
/// of about 100 x 40. \a look must outlive the calls. Together with
/// every_look_call() every drawing method of ControlLook up to its interface
/// version 28.
/// \param look The look whose methods the calls draw with; kept by reference.
/// \return One LookCall per added method and per variant that draws a
/// different shape, named after the method and its variant.
[[nodiscard]] inline std::vector<LookCall> every_added_look_call(
    const look::ControlLook& look) {
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  const gfx::Color red{1, 0, 0, 1};
  std::vector<LookCall> calls = {
      {.name = "DrawSwitch",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             gfx::Rect frame{r.x0, r.y0, r.x0 + 54, r.y0 + 24};
             look.draw_switch(c, frame, panel, f);
           }},
      {.name = "DrawStepperButton",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             gfx::Rect up{r.x0, r.y0, r.x0 + 20, r.y0 + 12};
             gfx::Rect down{r.x0, r.y0 + 12, r.x0 + 20, r.y0 + 24};
             look.draw_stepper_button(c, up, panel, f,
                                      look::ArrowDirection::up);
             look.draw_stepper_button(c, down, panel, f,
                                      look::ArrowDirection::down);
           }},
      {.name = "DrawTabContentFrame",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags) {
             look.draw_tab_content_frame(c, r, panel, look::all_borders);
           }},
      {.name = "DrawOverlayScrollBar",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             const gfx::Rect bar{r.x0, r.y1 - 16, r.x1, r.y1};
             const gfx::Rect thumb{r.x0 + 20, bar.y0, r.x0 + 60, bar.y1};
             look.draw_overlay_scroll_bar(c, bar, thumb, panel, f,
                                          layout::Orientation::horizontal, 1);
           }},
      {.name = "DrawMenuShadow",
       .draw =
           [&look](look::DrawContext& c, gfx::Rect& r,
                   look::ControlStateFlags) {
             look.draw_menu_shadow(c, r.inset_by_copy(20, 8));
           }},
      {.name = "DrawMenuItemMark",
       .draw =
           [&look](look::DrawContext& c, gfx::Rect& r,
                   look::ControlStateFlags f) {
             look.draw_menu_item_mark(c, {r.x0, r.y0, r.x0 + 26, r.y0 + 24},
                                      {0, 0, 0, 1}, f);
           }},
      {.name = "DrawMenuBarItemBackground",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_menu_bar_item_background(c, r, panel, f);
           }},
      {.name = "DrawSpinnerButton",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             const look::BorderFlags middle =
                 look::Border::top | look::Border::bottom;
             gfx::Rect down{r.x0, r.y0, r.x0 + 32, r.y0 + 32};
             gfx::Rect up{r.x0 + 32, r.y0, r.x0 + 64, r.y0 + 32};
             look.draw_spinner_button(c, down, panel, f, middle);
             look.draw_spinner_button(c, up, panel, f,
                                      middle | look::Border::right);
           }},
      {.name = "DrawColumnTitleBackground",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags f) {
             look.draw_column_title_background(c, r, panel, f);
           }},
      {.name = "DrawColumnTitleSeparator",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags) {
             look.draw_column_title_separator(c, r, panel, panel,
                                              layout::Orientation::horizontal);
             look.draw_column_title_separator(
                 c, {r.x0 + 40, r.y0, r.x0 + 41, r.y1}, panel, panel,
                 layout::Orientation::vertical);
           }},
      {.name = "DrawSortIndicator",
       .draw =
           [=, &look](look::DrawContext& c, gfx::Rect& r,
                      look::ControlStateFlags) {
             look.draw_sort_indicator(c, {r.x0, r.y0, r.x0 + 7, r.y0 + 4.5F},
                                      panel, true, true);
             look.draw_sort_indicator(c,
                                      {r.x0 + 20, r.y0, r.x0 + 27, r.y0 + 4.5F},
                                      panel, false, true);
           }},
  };
  static const auto row_names = std::to_array<const char*>(
      {"DrawListRow List", "DrawListRow Outline", "DrawListRow Columns",
       "DrawListRow SidebarList", "DrawListRow SidebarOutline"});
  static const auto latch_names = std::to_array<const char*>(
      {"DrawListLatch List", "DrawListLatch Outline", "DrawListLatch Columns",
       "DrawListLatch SidebarList", "DrawListLatch SidebarOutline"});
  const auto kinds = std::to_array<look::ListKind>(
      {look::ListKind::list, look::ListKind::outline, look::ListKind::columns,
       look::ListKind::sidebar_list, look::ListKind::sidebar_outline});
  for (std::size_t i = 0; i < std::size(kinds); i++) {
    const look::ListKind kind = kinds.at(i);
    calls.push_back({.name = row_names.at(i),
                     .draw = [=, &look](look::DrawContext& c, gfx::Rect& r,
                                        look::ControlStateFlags f) {
                       look.draw_list_row(c, {r.x0, r.y0, r.x1, r.y0 + 24},
                                          panel, f, kind);
                     }});
    calls.push_back({.name = latch_names.at(i),
                     .draw = [=, &look](look::DrawContext& c, gfx::Rect& r,
                                        look::ControlStateFlags f) {
                       look.draw_list_latch(c,
                                            {r.x0, r.y0, r.x0 + 14, r.y0 + 14},
                                            panel, true, f, kind);
                     }});
  }
  calls.push_back({.name = "DrawButtonFocusRing",
                   .draw = [=, &look](look::DrawContext& c, gfx::Rect& r,
                                      look::ControlStateFlags f) {
                     look.draw_button_focus_ring(
                         c, r, panel, f | look::ControlState::focused);
                   }});
  static const auto well_names = std::to_array<const char*>(
      {"DrawColorWell Default", "DrawColorWell Minimal",
       "DrawColorWell Expanded"});
  const auto styles = std::to_array<look::ColorWellStyle>(
      {look::ColorWellStyle::standard, look::ColorWellStyle::minimal,
       look::ColorWellStyle::expanded});
  for (std::size_t i = 0; i < std::size(styles); i++) {
    const look::ColorWellStyle style = styles.at(i);
    calls.push_back(
        {.name = well_names.at(i),
         .draw = [=, &look](look::DrawContext& c, gfx::Rect& r,
                            look::ControlStateFlags f) {
           const gfx::Size size = look.color_well_size(c.text, style);
           look.draw_color_well(c, {r.x0, r.y0, r.x0 + size.w, r.y0 + size.h},
                                panel, red, style, f);
         }});
  }
  return calls;
}

/// No flags and every state that changes the drawing: disabled, activated,
/// focused, default button, hover, partially activated, and a mix.
/// \return The states, the empty flags first.
[[nodiscard]] inline std::vector<look::ControlStateFlags> look_states() {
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
