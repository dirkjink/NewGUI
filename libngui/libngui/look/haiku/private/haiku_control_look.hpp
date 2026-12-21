/*
 * Copyright 2009-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/private/interface/HaikuControlLook.h (commit
 * b1d497bb69), Haiku's default BControlLook, line by line over the internal
 * compatibility layer (specification 17, 23.2: M13-Haiku). The adapter
 * PortedLook makes an ngui::look::ControlLook of it.
 *
 * Changes to the original, each marked with "NewGUI:" in the code:
 * - The halo of labels on Haiku's desktop (glow, outline) is drawn for
 *   look::ControlState::label_halo, which the caller sets, without Haiku's
 *   mutable cache of the workspace's background settings (specification
 *   18.3, L4).
 * - Flags(BControl*) comes with the controls (L8).
 * - No parent view: a flat button takes its base color instead of the
 *   parent's low color.
 * - be_plain_font is the plain font of the TextSystem, and ui_color() without
 *   a view reads the Palette, both given to the constructor.
 */
#pragma once

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/control_look.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdint>

namespace ngui::compat {

class HaikuControlLook : public ControlLook {
 public:
  HaikuControlLook(const text::TextSystem& text, const look::Palette& palette);
  virtual ~HaikuControlLook();
  HaikuControlLook(const HaikuControlLook&) = delete;
  HaikuControlLook& operator=(const HaikuControlLook&) = delete;
  HaikuControlLook(HaikuControlLook&&) = delete;
  HaikuControlLook& operator=(HaikuControlLook&&) = delete;

  [[nodiscard]] virtual layout::Alignment default_label_alignment() const;
  [[nodiscard]] virtual float default_label_spacing() const;

  [[nodiscard]] virtual float default_item_spacing() const;

  virtual void draw_button_frame(CompatView* view, Rect& rect,
                                 const Rect& update_rect, const RgbColor& base,
                                 const RgbColor& background,
                                 look::ControlStateFlags flags = {},
                                 look::BorderFlags borders = look::all_borders);
  virtual void draw_button_frame(CompatView* view, Rect& rect,
                                 const Rect& update_rect, float radius,
                                 const RgbColor& base,
                                 const RgbColor& background,
                                 look::ControlStateFlags flags = {},
                                 look::BorderFlags borders = look::all_borders);
  virtual void draw_button_frame(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      const RgbColor& background, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_button_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);
  virtual void draw_button_background(
      CompatView* view, Rect& rect, const Rect& update_rect, float radius,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);
  virtual void draw_button_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);

  virtual void draw_menu_bar_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_menu_field_frame(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, const RgbColor& background,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);
  virtual void draw_menu_field_frame(
      CompatView* view, Rect& rect, const Rect& update_rect, float radius,
      const RgbColor& base, const RgbColor& background,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);
  virtual void draw_menu_field_frame(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      const RgbColor& background, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_menu_field_background(CompatView* view, Rect& rect,
                                          const Rect& update_rect,
                                          const RgbColor& base,
                                          bool popup_indicator,
                                          look::ControlStateFlags flags = {});
  virtual void draw_menu_field_background(CompatView* view, Rect& rect,
                                          const Rect& update_rect, float radius,
                                          const RgbColor& base,
                                          bool popup_indicator,
                                          look::ControlStateFlags flags = {});
  virtual void draw_menu_field_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base, bool popup_indicator,
      look::ControlStateFlags flags = {});
  virtual void draw_menu_field_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_menu_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_menu_item_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_status_bar(CompatView* view, Rect& rect,
                               const Rect& update_rect, const RgbColor& base,
                               const RgbColor& bar_color,
                               float progress_position);

  virtual void draw_check_box(CompatView* view, Rect& rect,
                              const Rect& update_rect, const RgbColor& base,
                              look::ControlStateFlags flags = {});

  virtual void draw_radio_button(CompatView* view, Rect& rect,
                                 const Rect& update_rect, const RgbColor& base,
                                 look::ControlStateFlags flags = {});

  virtual void draw_scroll_bar_border(CompatView* view, Rect rect,
                                      const Rect& update_rect,
                                      const RgbColor& base,
                                      look::ControlStateFlags flags,
                                      layout::Orientation orientation);
  virtual void draw_scroll_bar_button(
      CompatView* view, Rect rect, const Rect& update_rect,
      const RgbColor& base, const RgbColor& text, look::ControlStateFlags flags,
      look::ArrowDirection direction, layout::Orientation orientation,
      bool down = false);
  virtual void draw_scroll_bar_background(CompatView* view, Rect& rect1,
                                          Rect& rect2, const Rect& update_rect,
                                          const RgbColor& base,
                                          look::ControlStateFlags flags,
                                          layout::Orientation orientation);
  virtual void draw_scroll_bar_background(CompatView* view, Rect& rect,
                                          const Rect& update_rect,
                                          const RgbColor& base,
                                          look::ControlStateFlags flags,
                                          layout::Orientation orientation);
  virtual void draw_scroll_bar_thumb(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags,
      layout::Orientation orientation,
      look::KnobStyle knob_style = look::KnobStyle::none);

  virtual void draw_scroll_view_frame(
      CompatView* view, Rect& rect, const Rect& update_rect,
      Rect vertical_scroll_bar_frame, Rect horizontal_scroll_bar_frame,
      const RgbColor& base, BorderStyle border_style,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_arrow_shape(CompatView* view, Rect& rect,
                                const Rect& update_rect, const RgbColor& base,
                                look::ArrowDirection direction,
                                look::ControlStateFlags flags = {},
                                float tint = look::darken_max_tint);

  virtual RgbColor slider_bar_color(const RgbColor& base);

  virtual void draw_slider_bar(CompatView* view, Rect rect,
                               const Rect& update_rect, const RgbColor& base,
                               RgbColor left_fill_color,
                               RgbColor right_fill_color, float slider_scale,
                               look::ControlStateFlags flags,
                               layout::Orientation orientation);
  virtual void draw_slider_bar(CompatView* view, Rect rect,
                               const Rect& update_rect, const RgbColor& base,
                               RgbColor fill_color,
                               look::ControlStateFlags flags,
                               layout::Orientation orientation);

  virtual void draw_slider_thumb(CompatView* view, Rect& rect,
                                 const Rect& update_rect, const RgbColor& base,
                                 look::ControlStateFlags flags,
                                 layout::Orientation orientation);

  virtual void draw_slider_triangle(CompatView* view, Rect& rect,
                                    const Rect& update_rect,
                                    const RgbColor& base,
                                    look::ControlStateFlags flags,
                                    layout::Orientation orientation);
  virtual void draw_slider_triangle(CompatView* view, Rect& rect,
                                    const Rect& update_rect,
                                    const RgbColor& base, const RgbColor& fill,
                                    look::ControlStateFlags flags,
                                    layout::Orientation orientation);

  virtual void draw_slider_hash_marks(CompatView* view, Rect& rect,
                                      const Rect& update_rect,
                                      const RgbColor& base, std::int32_t count,
                                      HashMarkLocation location,
                                      look::ControlStateFlags flags,
                                      layout::Orientation orientation);

  virtual void draw_tab_frame(CompatView* view, Rect& rect,
                              const Rect& update_rect, const RgbColor& base,
                              look::ControlStateFlags flags = {},
                              look::BorderFlags borders = look::all_borders,
                              BorderStyle border_style = BorderStyle::fancy,
                              look::Border side = look::Border::top);
  virtual void draw_active_tab(CompatView* view, Rect& rect,
                               const Rect& update_rect, const RgbColor& base,
                               look::ControlStateFlags flags = {},
                               look::BorderFlags borders = look::all_borders,
                               look::Border side = look::Border::top,
                               std::int32_t index = 0,
                               std::int32_t selected = -1,
                               std::int32_t first = 0, std::int32_t last = 0);
  virtual void draw_inactive_tab(CompatView* view, Rect& rect,
                                 const Rect& update_rect, const RgbColor& base,
                                 look::ControlStateFlags flags = {},
                                 look::BorderFlags borders = look::all_borders,
                                 look::Border side = look::Border::top,
                                 std::int32_t index = 0,
                                 std::int32_t selected = -1,
                                 std::int32_t first = 0, std::int32_t last = 0);

  virtual void draw_splitter(CompatView* view, Rect& rect,
                             const Rect& update_rect, const RgbColor& base,
                             layout::Orientation orientation,
                             look::ControlStateFlags flags = {},
                             look::BorderFlags borders = look::all_borders);

  // various borders

  virtual void draw_border(CompatView* view, Rect& rect,
                           const Rect& update_rect, const RgbColor& base,
                           BorderStyle border_style,
                           look::ControlStateFlags flags = {},
                           look::BorderFlags borders = look::all_borders);

  virtual void draw_raised_border(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_group_frame(CompatView* view, Rect& rect,
                                const Rect& update_rect, const RgbColor& base,
                                look::BorderFlags borders = look::all_borders);

  virtual void draw_text_control_border(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  // aligned labels

  virtual void draw_label(CompatView* view, const char* label, Rect rect,
                          const Rect& update_rect, const RgbColor& base,
                          look::ControlStateFlags flags,
                          const RgbColor* text_color = nullptr);
  virtual void draw_label(CompatView* view, const char* label, Rect rect,
                          const Rect& update_rect, const RgbColor& base,
                          look::ControlStateFlags flags,
                          const layout::Alignment& alignment,
                          const RgbColor* text_color = nullptr);
  virtual void draw_label(CompatView* view, const char* label,
                          const RgbColor& base, look::ControlStateFlags flags,
                          const Point& where,
                          const RgbColor* text_color = nullptr);

  virtual void draw_label(CompatView* view, const char* label,
                          const Bitmap* icon, Rect rect,
                          const Rect& update_rect, const RgbColor& base,
                          look::ControlStateFlags flags,
                          const layout::Alignment& alignment,
                          const RgbColor* text_color = nullptr);

  virtual void get_frame_insets(look::FrameType frame_type,
                                look::ControlStateFlags flags, float& left,
                                float& top, float& right, float& bottom);
  virtual void get_background_insets(look::BackgroundType background_type,
                                     look::ControlStateFlags flags, float& left,
                                     float& top, float& right, float& bottom);

  virtual void draw_button_with_pop_up_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);
  virtual void draw_button_with_pop_up_background(
      CompatView* view, Rect& rect, const Rect& update_rect, float radius,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);
  virtual void draw_button_with_pop_up_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);

 protected:
  void draw_button_frame_with_radii(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      const RgbColor& background, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  static void draw_outer_resessed_frame(
      CompatView* view, Rect& rect, const RgbColor& base,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  static void draw_frame(CompatView* view, Rect& rect, const RgbColor& left,
                         const RgbColor& top, const RgbColor& right,
                         const RgbColor& bottom,
                         look::BorderFlags borders = look::all_borders);
  static void draw_frame(CompatView* view, Rect& rect, const RgbColor& left,
                         const RgbColor& top, const RgbColor& right,
                         const RgbColor& bottom, const RgbColor& right_top,
                         const RgbColor& left_bottom,
                         look::BorderFlags borders = look::all_borders);

  // NewGUI: hooks, not virtual in Haiku: FlatControlLook overrides this one
  // and draw_menu_field_background_outside() below, so that the overloads of
  // draw_button_with_pop_up_background() and draw_menu_field_background()
  // it takes over from here draw with its own.
  virtual void draw_button_background_with_radii(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      bool popup_indicator = false, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);
  void draw_flat_button_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, bool popup_indicator = false,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);
  void draw_non_flat_button_background(
      CompatView* view, Rect& rect, const Rect& update_rect, Region& clipping,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      bool popup_indicator = false, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);

  static void draw_pop_up_marker(CompatView* view, const Rect& rect,
                                 const RgbColor& base,
                                 look::ControlStateFlags flags);

  // NewGUI: a hook, see draw_button_background_with_radii()
  virtual void draw_menu_field_background_outside(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      bool popup_indicator = false, look::ControlStateFlags flags = {});

  void draw_menu_field_background_inside(
      CompatView* view, Rect& rect, const Rect& update_rect,
      float left_top_radius, float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const RgbColor& base,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  // Rounded corner methods
  static void draw_round_corner_left_top(CompatView* view, Rect& corner_rect,
                                         const Rect& update_rect,
                                         const RgbColor& background,
                                         const RgbColor& edge_color,
                                         const RgbColor& frame_color,
                                         const RgbColor& bevel_color,
                                         const GradientLinear& fill_gradient);

  static void draw_round_corner_frame_left_top(CompatView* view,
                                               Rect& corner_rect,
                                               const Rect& update_rect,
                                               const RgbColor& background,
                                               const RgbColor& edge_color,
                                               const RgbColor& frame_color);

  static void draw_round_corner_background_left_top(
      CompatView* view, Rect& corner_rect, const Rect& update_rect,
      const RgbColor& bevel_color, const GradientLinear& fill_gradient);

  static void draw_round_corner_right_top(
      CompatView* view, Rect& corner_rect, const Rect& update_rect,
      const RgbColor& background, const RgbColor& edge_top_color,
      const RgbColor& edge_right_color, const RgbColor& frame_top_color,
      const RgbColor& frame_right_color, const RgbColor& bevel_top_color,
      const RgbColor& bevel_right_color, const GradientLinear& fill_gradient);

  static void draw_round_corner_frame_right_top(
      CompatView* view, Rect& corner_rect, const Rect& update_rect,
      const RgbColor& background, const RgbColor& edge_top_color,
      const RgbColor& edge_right_color, const RgbColor& frame_top_color,
      const RgbColor& frame_right_color);

  static void draw_round_corner_background_right_top(
      CompatView* view, Rect& corner_rect, const Rect& update_rect,
      const RgbColor& bevel_top_color, const RgbColor& bevel_right_color,
      const GradientLinear& fill_gradient);

  static void draw_round_corner_left_bottom(
      CompatView* view, Rect& corner_rect, const Rect& update_rect,
      const RgbColor& background, const RgbColor& edge_left_color,
      const RgbColor& edge_bottom_color, const RgbColor& frame_left_color,
      const RgbColor& frame_bottom_color, const RgbColor& bevel_left_color,
      const RgbColor& bevel_bottom_color, const GradientLinear& fill_gradient);

  static void draw_round_corner_frame_left_bottom(
      CompatView* view, Rect& corner_rect, const Rect& update_rect,
      const RgbColor& background, const RgbColor& edge_left_color,
      const RgbColor& edge_bottom_color, const RgbColor& frame_left_color,
      const RgbColor& frame_bottom_color);

  static void draw_round_corner_background_left_bottom(
      CompatView* view, Rect& corner_rect, const Rect& update_rect,
      const RgbColor& bevel_left_color, const RgbColor& bevel_bottom_color,
      const GradientLinear& fill_gradient);

  static void draw_round_corner_right_bottom(
      CompatView* view, Rect& corner_rect, const Rect& update_rect,
      const RgbColor& background, const RgbColor& edge_color,
      const RgbColor& frame_color, const RgbColor& bevel_color,
      const GradientLinear& fill_gradient);

  static void draw_round_corner_frame_right_bottom(CompatView* view,
                                                   Rect& corner_rect,
                                                   const Rect& update_rect,
                                                   const RgbColor& background,
                                                   const RgbColor& edge_color,
                                                   const RgbColor& frame_color);

  static void draw_round_corner_background_right_bottom(
      CompatView* view, Rect& corner_rect, const Rect& update_rect,
      const RgbColor& bevel_color, const GradientLinear& fill_gradient);

  static void draw_round_bar_corner(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& edge_light_color, const RgbColor& edge_shadow_color,
      const RgbColor& frame_light_color, const RgbColor& frame_shadow_color,
      const RgbColor& fill_light_color, const RgbColor& fill_shadow_color,
      float left_inset, float top_inset, float right_inset, float bottom_inset,
      layout::Orientation orientation);

  // Border color methods
  static RgbColor edge_color(const RgbColor& base, bool shadow,
                             look::ControlStateFlags flags);

  RgbColor frame_light_color(const RgbColor& base,
                             look::ControlStateFlags flags);

  RgbColor frame_shadow_color(const RgbColor& base,
                              look::ControlStateFlags flags);

  static RgbColor bevel_light_color(const RgbColor& base,
                                    look::ControlStateFlags flags);

  static RgbColor bevel_shadow_color(const RgbColor& base,
                                     look::ControlStateFlags flags);

  // Background gradient methods
  static void fill_gradient(
      CompatView* view, const Rect& rect, const RgbColor& base, float top_tint,
      float bottom_tint,
      layout::Orientation orientation = layout::Orientation::horizontal);

  static void fill_glossy_gradient(
      CompatView* view, const Rect& rect, const RgbColor& base, float top_tint,
      float middle1_tint, float middle2_tint, float bottom_tint,
      layout::Orientation orientation = layout::Orientation::horizontal);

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

  // NewGUI: instead of the static BControlLook
  // method, with this look's item spacing.
  [[nodiscard]] float compose_spacing(float spacing) const;
  // NewGUI: ui_color() from the palette.
  [[nodiscard]] RgbColor ui_color(look::ColorRole which) const;

  bool radio_button_and_check_box_mark_color(
      const RgbColor& base, RgbColor& color,
      look::ControlStateFlags flags) const;

 private:
  // NewGUI: for be_plain_font.
  const text::TextSystem& text_;
  // NewGUI: for ui_color() without a view.
  const look::Palette& palette_;
};

}  // namespace ngui::compat
