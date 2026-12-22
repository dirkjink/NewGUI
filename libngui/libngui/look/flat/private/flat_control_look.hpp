/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/FlatControlLook/FlatControlLook.h
 * (commit b1d497bb69), the look "flat". flat_control_look.cpp lists the changes
 * to the original.
 */
#pragma once

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdint>
#include <memory>

namespace ngui::look::details {

// Every button and frame has the same small radius, except where a menu field
// gets its own.
class FlatControlLook final : public HaikuControlLook {
 public:
  // The overloads that only pass on to one that Flat overrides.
  using HaikuControlLook::draw_button_with_pop_up_background;
  using HaikuControlLook::draw_menu_field_background;
  using HaikuControlLook::draw_scroll_bar_background;
  using HaikuControlLook::draw_slider_bar;

  [[nodiscard]] LookInfo info() const override;
  [[nodiscard]] std::unique_ptr<WindowDecorator> create_window_decorator(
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
  void draw_scroll_view_frame(DrawContext& context, gfx::Rect& rect,
                              gfx::Rect vertical_scroll_bar_frame,
                              gfx::Rect horizontal_scroll_bar_frame,
                              const gfx::Color& base, BorderStyle border_style,
                              ControlStateFlags flags,
                              BorderFlags borders) const override;
  [[nodiscard]] gfx::Color slider_bar_color(
      const Palette& palette, const gfx::Color& base) const override;
  void draw_slider_bar(DrawContext& context, gfx::Rect rect,
                       const gfx::Color& base, gfx::Color fill_color,
                       ControlStateFlags flags,
                       layout::Orientation orientation) const override;
  void draw_slider_thumb(DrawContext& context, gfx::Rect& rect,
                         const gfx::Color& base, ControlStateFlags flags,
                         layout::Orientation orientation) const override;
  void draw_active_tab(DrawContext& context, gfx::Rect& rect,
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

 protected:
  void draw_button_face(DrawContext& context, gfx::Rect& rect,
                        const gfx::Radii& radii, const gfx::Color& base,
                        bool popup_indicator, ControlStateFlags flags,
                        BorderFlags borders,
                        layout::Orientation orientation) const override;
  void draw_menu_field_face(DrawContext& context, gfx::Rect& rect,
                            const gfx::Radii& radii, const gfx::Color& base,
                            bool popup_indicator,
                            ControlStateFlags flags) const override;
};

}  // namespace ngui::look::details
