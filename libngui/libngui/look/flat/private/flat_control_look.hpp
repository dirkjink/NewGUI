/*
 * Copyright 2009-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/FlatControlLook/FlatControlLook.h
 * (commit b1d497bb69), the flat control look, line by line over the internal
 * compatibility layer (specification 17, 23.2: M13-Flat). The adapter
 * PortedLook makes an ngui::look::ControlLook of it.
 *
 * Changes to the original, each marked with "NewGUI:" in the code:
 * - It is built into the toolkit, not an add-on: no instantiate_control_look().
 * - The TextSystem and the Palette are given to the constructor, as to
 *   HaikuControlLook.
 *
 * Authors (Haiku):
 *      François Revol, revol@free.fr
 *      Nahuel Tello, ntello@unarix.com.ar
 */
#pragma once

#include <libngui/compat/private/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/text/text_system.hpp>

namespace ngui::compat {

class FlatControlLook : public HaikuControlLook {
 public:
  FlatControlLook(const text::TextSystem& text, const look::Palette& palette);
  ~FlatControlLook() override;
  FlatControlLook(const FlatControlLook&) = delete;
  FlatControlLook& operator=(const FlatControlLook&) = delete;
  FlatControlLook(FlatControlLook&&) = delete;
  FlatControlLook& operator=(FlatControlLook&&) = delete;

  void draw_button_frame(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, const RgbColor& background,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders) override;
  void draw_button_frame(
      CompatView* view, Rect& rect, const Rect& update_rect, float radius,
      const RgbColor& base, const RgbColor& background,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders) override;
  void draw_button_frame(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      const RgbColor& background, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders) override;

  void draw_menu_bar_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags,
      look::BorderFlags borders = look::all_borders) override;
  void draw_menu_item_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders) override;
  void draw_menu_field_frame(CompatView* view, Rect& rect,
                             const Rect& update_rect, const RgbColor& base,
                             const RgbColor& background,
                             look::ControlStateFlags flags,
                             look::BorderFlags borders) override;
  void draw_menu_field_frame(CompatView* view, Rect& rect,
                             const Rect& update_rect, float radius,
                             const RgbColor& base, const RgbColor& background,
                             look::ControlStateFlags flags,
                             look::BorderFlags borders) override;
  void draw_menu_field_frame(CompatView* view, Rect& rect,
                             const Rect& update_rect, float left_top_radius,
                             float right_top_radius, float left_bottom_radius,
                             float right_bottom_radius, const RgbColor& base,
                             const RgbColor& background,
                             look::ControlStateFlags flags,
                             look::BorderFlags borders) override;

  void draw_menu_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders) override;

  void draw_scroll_bar_border(CompatView* view, Rect rect,
                              const Rect& update_rect, const RgbColor& base,
                              look::ControlStateFlags flags,
                              layout::Orientation orientation) override;
  void draw_scroll_bar_button(CompatView* view, Rect rect,
                              const Rect& update_rect, const RgbColor& base,
                              const RgbColor& text,
                              look::ControlStateFlags flags,
                              look::ArrowDirection direction,
                              layout::Orientation orientation,
                              bool down = false) override;
  void draw_scroll_bar_background(CompatView* view, Rect& rect1, Rect& rect2,
                                  const Rect& update_rect, const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  layout::Orientation orientation) override;
  void draw_scroll_bar_background(CompatView* view, Rect& rect,
                                  const Rect& update_rect, const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  layout::Orientation orientation) override;
  void draw_scroll_bar_thumb(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags,
      layout::Orientation orientation,
      look::KnobStyle knob_style = look::KnobStyle::none) override;

  void draw_scroll_view_frame(
      CompatView* view, Rect& rect, const Rect& update_rect,
      Rect vertical_scroll_bar_frame, Rect horizontal_scroll_bar_frame,
      const RgbColor& base, BorderStyle border_style,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders) override;

  RgbColor slider_bar_color(const RgbColor& base) override;

  void draw_slider_bar(CompatView* view, Rect rect, const Rect& update_rect,
                       const RgbColor& base, RgbColor left_fill_color,
                       RgbColor right_fill_color, float slider_scale,
                       look::ControlStateFlags flags,
                       layout::Orientation orientation) override;
  void draw_slider_bar(CompatView* view, Rect rect, const Rect& update_rect,
                       const RgbColor& base, RgbColor fill_color,
                       look::ControlStateFlags flags,
                       layout::Orientation orientation) override;

  void draw_slider_thumb(CompatView* view, Rect& rect, const Rect& update_rect,
                         const RgbColor& base, look::ControlStateFlags flags,
                         layout::Orientation orientation) override;

  void draw_active_tab(CompatView* view, Rect& rect, const Rect& update_rect,
                       const RgbColor& base, look::ControlStateFlags flags = {},
                       look::BorderFlags borders = look::all_borders,
                       look::Border side = look::Border::top,
                       std::int32_t index = 0, std::int32_t selected = -1,
                       std::int32_t first = 0, std::int32_t last = 0) override;

  void draw_button_background(CompatView* view, Rect& rect,
                              const Rect& update_rect, const RgbColor& base,
                              look::ControlStateFlags flags = {},
                              look::BorderFlags borders = look::all_borders,
                              layout::Orientation orientation =
                                  layout::Orientation::horizontal) override;
  void draw_button_background(CompatView* view, Rect& rect,
                              const Rect& update_rect, float radius,
                              const RgbColor& base,
                              look::ControlStateFlags flags = {},
                              look::BorderFlags borders = look::all_borders,
                              layout::Orientation orientation =
                                  layout::Orientation::horizontal) override;
  void draw_button_background(CompatView* view, Rect& rect,
                              const Rect& update_rect, float left_top_radius,
                              float right_top_radius, float left_bottom_radius,
                              float right_bottom_radius, const RgbColor& base,
                              look::ControlStateFlags flags = {},
                              look::BorderFlags borders = look::all_borders,
                              layout::Orientation orientation =
                                  layout::Orientation::horizontal) override;

  void draw_button_with_pop_up_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation =
          layout::Orientation::horizontal) override;
  void draw_button_with_pop_up_background(
      CompatView* view, Rect& rect, const Rect& update_rect, float radius,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation =
          layout::Orientation::horizontal) override;
  void draw_button_with_pop_up_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation =
          layout::Orientation::horizontal) override;

  void draw_group_frame(CompatView* view, Rect& rect, const Rect& update_rect,
                        const RgbColor& base,
                        look::BorderFlags borders = look::all_borders) override;

  void draw_text_control_border(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders) override;

  void draw_menu_field_background(CompatView* view, Rect& rect,
                                  const Rect& update_rect, const RgbColor& base,
                                  bool popup_indicator,
                                  look::ControlStateFlags flags) override;
  void draw_menu_field_background(CompatView* view, Rect& rect,
                                  const Rect& update_rect, const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  look::BorderFlags borders) override;
  void draw_menu_field_background(CompatView* view, Rect& rect,
                                  const Rect& update_rect, float radius,
                                  const RgbColor& base, bool popup_indicator,
                                  look::ControlStateFlags flags) override;
  void draw_menu_field_background(CompatView* view, Rect& rect,
                                  const Rect& update_rect,
                                  float left_top_radius, float right_top_radius,
                                  float left_bottom_radius,
                                  float right_bottom_radius,
                                  const RgbColor& base, bool popup_indicator,
                                  look::ControlStateFlags flags) override;
  void draw_splitter(CompatView* view, Rect& rect, const Rect& update_rect,
                     const RgbColor& base, layout::Orientation orientation,
                     look::ControlStateFlags flags,
                     look::BorderFlags borders) override;
  void draw_raised_border(CompatView* view, Rect& rect, const Rect& update_rect,
                          const RgbColor& base, look::ControlStateFlags flags,
                          look::BorderFlags borders) override;
  void draw_border(CompatView* view, Rect& rect, const Rect& update_rect,
                   const RgbColor& base, BorderStyle border_style,
                   look::ControlStateFlags flags,
                   look::BorderFlags borders) override;

 protected:
  void draw_button_background_with_radii(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      bool popup_indicator = false, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);
  void draw_non_flat_button_background(
      CompatView* view, Rect& rect, const Rect& update_rect, Region& clipping,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base, bool popup_indicator,
      look::ControlStateFlags flags, look::BorderFlags borders,
      layout::Orientation orientation);

  static void draw_menu_field_background_inside(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      look::ControlStateFlags flags, look::BorderFlags borders);
  void draw_menu_field_background_outside(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base, bool popup_indicator,
      look::ControlStateFlags flags);

  static void draw_outer_resessed_frame(
      CompatView* view, Rect& rect, const RgbColor& base, float contrast,
      float brightness, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  void draw_button_frame_with_radii(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      const RgbColor& background, float contrast, float brightness = 1.0F,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  static void draw_pop_up_marker(CompatView* view, const Rect& rect,
                                 const RgbColor& base,
                                 look::ControlStateFlags flags);

  static RgbColor edge_light_color(const RgbColor& base, float contrast,
                                   float brightness,
                                   look::ControlStateFlags flags);
  static RgbColor edge_shadow_color(const RgbColor& base, float contrast,
                                    float brightness,
                                    look::ControlStateFlags flags);

  static RgbColor bevel_light_color(const RgbColor& base,
                                    look::ControlStateFlags flags);

  static RgbColor bevel_shadow_color(const RgbColor& base,
                                     look::ControlStateFlags flags);

  static void make_gradient(
      GradientLinear& gradient, const Rect& rect, const RgbColor& base,
      float top_tint, float bottom_tint,
      layout::Orientation orientation = layout::Orientation::horizontal);

  static void make_glossy_gradient(
      GradientLinear& gradient, const Rect& rect, const RgbColor& base,
      float top_tint, float middle1_tint, float middle2_tint, float bottom_tint,
      layout::Orientation orientation = layout::Orientation::horizontal);

  static void make_button_gradient(
      GradientLinear& gradient, Rect& rect, const RgbColor& base,
      look::ControlStateFlags flags,
      layout::Orientation orientation = layout::Orientation::horizontal);

 private:
  // Colors of the rounded corners of a button frame.
  struct ButtonFrameCornerColors {
    RgbColor corner_bg_color;
    RgbColor edge_light_color;
    RgbColor edge_shadow_color;
    RgbColor frame_light_color;
    RgbColor frame_shadow_color;
  };

  // Draws the rounded corners of a button frame and clips them out of the
  // view.
  static void draw_button_frame_corners(
      CompatView* view, const Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, look::BorderFlags borders,
      const ButtonFrameCornerColors& colors);
};

}  // namespace ngui::compat
