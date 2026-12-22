/*
 * Copyright 2009-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/private/interface/HaikuControlLook.h (commit
 * b1d497bb69), the look "haiku", Haiku's default. haiku_control_look.cpp lists
 * the changes to the original.
 */
#pragma once

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdint>
#include <memory>
#include <string_view>

namespace ngui::look::details {

// The look Flat derives from it and draws most controls in its own way.
class HaikuControlLook : public ControlLook {
 public:
  [[nodiscard]] LookInfo info() const override;
  [[nodiscard]] layout::Alignment default_label_alignment() const override;
  [[nodiscard]] float default_label_spacing(
      const text::TextSystem& text) const override;
  [[nodiscard]] float default_item_spacing(
      const text::TextSystem& text) const override;
  void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags,
                         BorderFlags borders) const override;
  void draw_button_frame(DrawContext& context, gfx::Rect& rect, float radius,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags,
                         BorderFlags borders) const override;
  void draw_button_frame(DrawContext& context, gfx::Rect& rect,
                         float left_top_radius, float right_top_radius,
                         float left_bottom_radius, float right_bottom_radius,
                         const gfx::Color& base, const gfx::Color& background,
                         ControlStateFlags flags,
                         BorderFlags borders) const override;
  void draw_button_background(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base, ControlStateFlags flags,
                              BorderFlags borders,
                              layout::Orientation orientation) const override;
  void draw_button_background(DrawContext& context, gfx::Rect& rect,
                              float radius, const gfx::Color& base,
                              ControlStateFlags flags, BorderFlags borders,
                              layout::Orientation orientation) const override;
  void draw_button_background(DrawContext& context, gfx::Rect& rect,
                              float left_top_radius, float right_top_radius,
                              float left_bottom_radius,
                              float right_bottom_radius, const gfx::Color& base,
                              ControlStateFlags flags, BorderFlags borders,
                              layout::Orientation orientation) const override;
  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const override;
  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float radius,
      const gfx::Color& base, ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const override;
  void draw_button_with_pop_up_background(
      DrawContext& context, gfx::Rect& rect, float left_top_radius,
      float right_top_radius, float left_bottom_radius,
      float right_bottom_radius, const gfx::Color& base,
      ControlStateFlags flags, BorderFlags borders,
      layout::Orientation orientation) const override;
  void draw_menu_bar_background(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base, ControlStateFlags flags,
                                BorderFlags borders) const override;
  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags,
                             BorderFlags borders) const override;
  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             float radius, const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags,
                             BorderFlags borders) const override;
  void draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                             float left_top_radius, float right_top_radius,
                             float left_bottom_radius,
                             float right_bottom_radius, const gfx::Color& base,
                             const gfx::Color& background,
                             ControlStateFlags flags,
                             BorderFlags borders) const override;
  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base, bool popup_indicator,
                                  ControlStateFlags flags) const override;
  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  float radius, const gfx::Color& base,
                                  bool popup_indicator,
                                  ControlStateFlags flags) const override;
  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  float left_top_radius, float right_top_radius,
                                  float left_bottom_radius,
                                  float right_bottom_radius,
                                  const gfx::Color& base, bool popup_indicator,
                                  ControlStateFlags flags) const override;
  void draw_menu_field_background(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  ControlStateFlags flags,
                                  BorderFlags borders) const override;
  void draw_menu_background(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, ControlStateFlags flags,
                            BorderFlags borders) const override;
  void draw_menu_item_background(DrawContext& context, gfx::Rect& rect,
                                 const gfx::Color& base,
                                 ControlStateFlags flags,
                                 BorderFlags borders) const override;
  void draw_status_bar(DrawContext& context, gfx::Rect& rect,
                       const gfx::Color& base, const gfx::Color& bar_color,
                       float progress_position) const override;
  void draw_check_box(DrawContext& context, gfx::Rect& rect,
                      const gfx::Color& base,
                      ControlStateFlags flags) const override;
  void draw_radio_button(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base,
                         ControlStateFlags flags) const override;
  void draw_scroll_bar_background(
      DrawContext& context, gfx::Rect& rect1, gfx::Rect& rect2,
      const gfx::Color& base, ControlStateFlags flags,
      layout::Orientation orientation) const override;
  void draw_scroll_bar_background(
      DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
      ControlStateFlags flags, layout::Orientation orientation) const override;
  void draw_scroll_bar_button(DrawContext& context, gfx::Rect rect,
                              const gfx::Color& base, const gfx::Color& text,
                              ControlStateFlags flags, ArrowDirection direction,
                              layout::Orientation orientation,
                              bool down) const override;
  void draw_scroll_bar_thumb(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base, ControlStateFlags flags,
                             layout::Orientation orientation,
                             KnobStyle knob_style) const override;
  void draw_scroll_bar_border(DrawContext& context, gfx::Rect rect,
                              const gfx::Color& base, ControlStateFlags flags,
                              layout::Orientation orientation) const override;
  [[nodiscard]] float scroll_bar_width(
      const text::TextSystem& text,
      layout::Orientation orientation) const override;
  void draw_scroll_view_frame(DrawContext& context, gfx::Rect& rect,
                              gfx::Rect vertical_scroll_bar_frame,
                              gfx::Rect horizontal_scroll_bar_frame,
                              const gfx::Color& base, BorderStyle border_style,
                              ControlStateFlags flags,
                              BorderFlags borders) const override;
  void draw_arrow_shape(DrawContext& context, gfx::Rect& rect,
                        const gfx::Color& base, ArrowDirection direction,
                        ControlStateFlags flags, float tint) const override;
  [[nodiscard]] gfx::Color slider_bar_color(
      const Palette& palette, const gfx::Color& base) const override;
  void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                       const gfx::Color& base, gfx::Color left_fill_color,
                       gfx::Color right_fill_color, float slider_scale,
                       ControlStateFlags flags,
                       layout::Orientation orientation) const override;
  void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                       const gfx::Color& base, gfx::Color fill_color,
                       ControlStateFlags flags,
                       layout::Orientation orientation) const override;
  void draw_slider_thumb(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, ControlStateFlags flags,
                         layout::Orientation orientation) const override;
  void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, ControlStateFlags flags,
                            layout::Orientation orientation) const override;
  void draw_slider_triangle(DrawContext& context, gfx::Rect& rect,
                            const gfx::Color& base, const gfx::Color& fill,
                            ControlStateFlags flags,
                            layout::Orientation orientation) const override;
  void draw_slider_hash_marks(DrawContext& context, gfx::Rect& rect,
                              const gfx::Color& base, std::int32_t count,
                              HashMarkLocation location,
                              ControlStateFlags flags,
                              layout::Orientation orientation) const override;
  void draw_tab_frame(DrawContext& context, gfx::Rect& rect,
                      const gfx::Color& base, ControlStateFlags flags,
                      BorderFlags borders, BorderStyle border_style,
                      Border side) const override;
  void draw_active_tab(DrawContext& context, gfx::Rect& rect,
                       const gfx::Color& base, ControlStateFlags flags,
                       BorderFlags borders, Border side, std::int32_t index,
                       std::int32_t selected, std::int32_t first,
                       std::int32_t last) const override;
  void draw_inactive_tab(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, ControlStateFlags flags,
                         BorderFlags borders, Border side, std::int32_t index,
                         std::int32_t selected, std::int32_t first,
                         std::int32_t last) const override;
  void draw_splitter(DrawContext& context, gfx::Rect& rect,
                     const gfx::Color& base, layout::Orientation orientation,
                     ControlStateFlags flags,
                     BorderFlags borders) const override;
  void draw_border(DrawContext& context, gfx::Rect& rect,
                   const gfx::Color& base, BorderStyle border_style,
                   ControlStateFlags flags, BorderFlags borders) const override;
  void draw_raised_border(DrawContext& context, gfx::Rect& rect,
                          const gfx::Color& base, ControlStateFlags flags,
                          BorderFlags borders) const override;
  void draw_group_frame(DrawContext& context, gfx::Rect& rect,
                        const gfx::Color& base,
                        BorderFlags borders) const override;
  void draw_text_control_border(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base, ControlStateFlags flags,
                                BorderFlags borders) const override;
  using ControlLook::draw_label;
  void draw_label(DrawContext& context, std::string_view label, gfx::Rect rect,
                  const gfx::Color& base, ControlStateFlags flags,
                  const gfx::Color* text_color) const override;
  void draw_label(DrawContext& context, std::string_view label, gfx::Rect rect,
                  const gfx::Color& base, ControlStateFlags flags,
                  const layout::Alignment& alignment,
                  const gfx::Color* text_color) const override;
  void draw_label(DrawContext& context, std::string_view label,
                  const gfx::Color& base, ControlStateFlags flags,
                  const gfx::Point& where,
                  const gfx::Color* text_color) const override;
  void draw_label(DrawContext& context, std::string_view label,
                  gfx::ImageHandle icon, gfx::Rect rect, const gfx::Color& base,
                  ControlStateFlags flags, const layout::Alignment& alignment,
                  const gfx::Color* text_color) const override;
  [[nodiscard]] Insets frame_insets(const text::TextSystem& text,
                                    FrameType frame_type,
                                    ControlStateFlags flags) const override;
  [[nodiscard]] Insets background_insets(
      const text::TextSystem& text, BackgroundType background_type,
      ControlStateFlags flags) const override;
  [[nodiscard]] std::unique_ptr<WindowDecorator> create_window_decorator(
      const text::TextSystem& text) const override;

 protected:
  // The background of every button; the overloads with radii of
  // draw_button_background() and draw_button_with_pop_up_background() end here.
  virtual void draw_button_face(DrawContext& context, gfx::Rect& rect,
                                const gfx::Radii& radii, const gfx::Color& base,
                                bool popup_indicator, ControlStateFlags flags,
                                BorderFlags borders,
                                layout::Orientation orientation) const;
  // The background of every menu field with or without an indicator.
  virtual void draw_menu_field_face(DrawContext& context, gfx::Rect& rect,
                                    const gfx::Radii& radii,
                                    const gfx::Color& base,
                                    bool popup_indicator,
                                    ControlStateFlags flags) const;
};

}  // namespace ngui::look::details
