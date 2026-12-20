/*
 * Copyright 2003-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.h
 * (commit b1d497bb69), BControlLook resembling BeOS R5, line by line over the
 * internal compatibility layer (specification 17, 23.2: M13-Be). The adapter
 * BeLook makes an ngui::look::ControlLook of it.
 *
 * Changes to the original, each marked with "NewGUI:" in the code:
 * - The halo of labels on Haiku's desktop (glow, outline) is drawn for
 *   look::ControlState::label_halo, which the caller sets, without Haiku's
 *   mutable cache of the workspace's background settings (specification
 *   18.3, L4).
 * - Flags(BControl*) comes with the controls (L8).
 * - B_OP_INVERT for the pressed button is replaced by a darkened, half
 *   transparent rectangle (specification 16).
 * - be_plain_font is the plain font of the TextSystem, and ui_color() without
 *   a view reads the Palette, both given to the constructor.
 */
#pragma once

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/control_look.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdint>

namespace ngui::compat {

class BeControlLook : public ControlLook {
 public:
  BeControlLook(const text::TextSystem& text, const look::Palette& palette);
  virtual ~BeControlLook();
  BeControlLook(const BeControlLook&) = delete;
  BeControlLook& operator=(const BeControlLook&) = delete;
  BeControlLook(BeControlLook&&) = delete;
  BeControlLook& operator=(BeControlLook&&) = delete;

  [[nodiscard]] virtual layout::Alignment default_label_alignment() const;
  [[nodiscard]] virtual float default_label_spacing() const;

  [[nodiscard]] virtual float default_item_spacing() const;

  virtual void draw_button_frame(CompatView* view, Rect& rect,
                                 const Rect& update_rect, const RgbColor& base,
                                 const RgbColor& background,
                                 look::ControlStateFlags flags = {},
                                 look::BorderFlags borders = look::all_borders);
  virtual void draw_button_frame(CompatView* view, Rect& rect,
                                 const Rect& update_rect, float /*unused*/,
                                 const RgbColor& base,
                                 const RgbColor& background,
                                 look::ControlStateFlags flags = {},
                                 look::BorderFlags borders = look::all_borders);
  virtual void draw_button_frame(CompatView* view, Rect& rect,
                                 const Rect& update_rect, float /*unused*/,
                                 float /*unused*/, float /*unused*/,
                                 float /*unused*/, const RgbColor& base,
                                 const RgbColor& background,
                                 look::ControlStateFlags flags = {},
                                 look::BorderFlags borders = look::all_borders);

  virtual void draw_button_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);
  virtual void draw_button_background(
      CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);
  virtual void draw_button_background(
      CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
      float /*unused*/, float /*unused*/, float /*unused*/,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);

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

  virtual void draw_menu_field_frame(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, const RgbColor& background,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);
  virtual void draw_menu_field_frame(
      CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
      const RgbColor& base, const RgbColor& background,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);
  virtual void draw_menu_field_frame(
      CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
      float /*unused*/, float /*unused*/, float /*unused*/,
      const RgbColor& base, const RgbColor& background,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_menu_bar_background(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  virtual void draw_menu_field_background(CompatView* view, Rect& rect,
                                          const Rect& update_rect,
                                          const RgbColor& base,
                                          bool popup_indicator,
                                          look::ControlStateFlags flags = {});
  virtual void draw_menu_field_background(CompatView* view, Rect& rect,
                                          const Rect& update_rect,
                                          float /*unused*/,
                                          const RgbColor& base,
                                          bool popup_indicator,
                                          look::ControlStateFlags flags = {});
  virtual void draw_menu_field_background(CompatView* view, Rect& rect,
                                          const Rect& update_rect,
                                          float /*unused*/, float /*unused*/,
                                          float /*unused*/, float /*unused*/,
                                          const RgbColor& base,
                                          bool popup_indicator,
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
  static void draw_button_frame_with_radii(
      CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
      float /*unused*/, float /*unused*/, float /*unused*/,
      const RgbColor& base, const RgbColor& background, float contrast,
      float brightness = 1.0, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  static void draw_button_background_with_radii(
      CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
      float /*unused*/, float /*unused*/, float /*unused*/,
      const RgbColor& base, bool popup_indicator = false,
      look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders,
      layout::Orientation orientation = layout::Orientation::horizontal);

  static void draw_pop_up_marker(CompatView* view, const Rect& rect,
                                 const RgbColor& base,
                                 look::ControlStateFlags flags);
  static void draw_menu_field_background_outside(
      CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
      float /*unused*/, float /*unused*/, float /*unused*/,
      const RgbColor& base, bool popup_indicator = false,
      look::ControlStateFlags flags = {});
  static void draw_menu_field_background_inside(
      CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
      float /*unused*/, float /*unused*/, float /*unused*/,
      const RgbColor& base, look::ControlStateFlags flags = {},
      look::BorderFlags borders = look::all_borders);

  static void draw_scroll_bar_background_first(CompatView* view, Rect& rect,
                                               const Rect& update_rect,
                                               const RgbColor& base,
                                               look::ControlStateFlags flags,
                                               layout::Orientation orientation);
  static void draw_scroll_bar_background_second(
      CompatView* view, Rect& rect, const Rect& update_rect,
      const RgbColor& base, look::ControlStateFlags flags,
      layout::Orientation orientation);
  static void draw_scroll_bar_knob_dot(CompatView* view, float hcenter,
                                       float vmiddle, RgbColor dark,
                                       RgbColor light,
                                       layout::Orientation orientation);
  static void draw_scroll_bar_knob_line(CompatView* view, float hcenter,
                                        float vmiddle, RgbColor dark,
                                        RgbColor light,
                                        layout::Orientation orientation);

  static void draw_frame(CompatView* view, Rect& rect, const RgbColor& left,
                         const RgbColor& top, const RgbColor& right,
                         const RgbColor& bottom,
                         look::BorderFlags borders = look::all_borders);

 private:
  // Draws the dots of a thumb's knob: center/middle, then the sides.
  static void draw_scroll_bar_knob_dots(CompatView* view, const Rect& rect,
                                        float hcenter, float vmiddle,
                                        const RgbColor& knob_dark,
                                        const RgbColor& knob_light,
                                        layout::Orientation orientation);
  // Draws the lines of a thumb's knob: center/middle, then the sides.
  static void draw_scroll_bar_knob_lines(CompatView* view, const Rect& rect,
                                         float hcenter, float vmiddle,
                                         const RgbColor& knob_dark,
                                         const RgbColor& knob_light,
                                         layout::Orientation orientation);

  // NewGUI: for be_plain_font.
  const text::TextSystem& text_;
  // NewGUI: for ui_color() without a view.
  const look::Palette& palette_;
};

}  // namespace ngui::compat
