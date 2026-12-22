/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the parts of controls that the looks Haiku and Flat draw alike,
 * each in its own colors.
 */
#pragma once

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/private/pixel_drawing.hpp>

#include <vector>

namespace ngui::look::details {

// The inside of a button: its round corners, clipped out of \a canvas
// afterwards. Needs a clip that the caller restores.
void fill_button_corners(gfx::Canvas& canvas, const gfx::Rect& rect,
                         const gfx::Radii& radii, const LitColors& bevel,
                         const PixelGradient& gradient, BorderFlags borders);

// Takes the indicator of a pop-up menu, \a width pixels wide with the line
// before it, off the right side of \a rect.
[[nodiscard]] gfx::Rect split_off_indicator(gfx::Rect& rect, float width);
// The line before the \a indicator, two pixels wide.
void draw_indicator_separator(gfx::Canvas& canvas, const gfx::Rect& indicator,
                              const gfx::Color& left, const gfx::Color& right);

// A flat button without frame: \a base and, with a pop-up menu, the marker in
// an indicator of \a indicator_width pixels (0 without one).
void draw_flat_button(gfx::Canvas& canvas, gfx::Rect& rect,
                      const gfx::Color& base, float indicator_width,
                      ControlStateFlags flags, BorderFlags borders);

// The triangle in the middle of an indicator, by its distances from there.
struct MarkerSize {
  float half_width;
  float above;
  float below;
};
void draw_pop_up_marker(gfx::Canvas& canvas, const gfx::Rect& indicator,
                        const MarkerSize& size, const gfx::Color& color);
// The marker of the look Haiku, which grows with the \a indicator.
void draw_growing_marker(gfx::Canvas& canvas, const gfx::Rect& indicator,
                         const gfx::Color& base, ControlStateFlags flags);

// The colors of a menu field, or of the field or indicator in it.
struct MenuFieldColors {
  LitColors outline;  // around it, seen at the round corners
  SideColors bevel;
  gfx::Color corners;  // of the bevel, at the right top and left bottom
};
void fill_menu_field(gfx::Canvas& canvas, gfx::Rect& rect,
                     const gfx::Radii& radii, const MenuFieldColors& colors,
                     const PixelGradient& gradient, BorderFlags borders);
// The color of a part of a menu field: \a base, darker for the indicator, which
// has no left border.
[[nodiscard]] gfx::Color menu_field_base(const gfx::Color& base,
                                         ControlStateFlags flags,
                                         BorderFlags borders);

// A menu field with an indicator and the line of \a spacing pixels between
// them.
struct MenuFieldParts {
  gfx::Rect field;
  gfx::Rect indicator;
  float spacing;
};
[[nodiscard]] MenuFieldParts split_menu_field(const gfx::Rect& rect,
                                              float indicator_width);
// The line at the left of the \a indicator, no wider than \a most.
void draw_menu_field_separator(gfx::Canvas& canvas, const gfx::Rect& indicator,
                               float spacing, float most,
                               const gfx::Color& color);

// The line around a scroll bar; for the focused view its left or top side is in
// \a highlight.
void draw_scroll_bar_frame(gfx::Canvas& canvas, const gfx::Rect& rect,
                           const gfx::Color& color, const gfx::Color& highlight,
                           ControlStateFlags flags,
                           layout::Orientation orientation);
// Three engraved lines across the middle of the thumb \a rect.
void draw_knob_lines(gfx::Canvas& canvas, const gfx::Rect& rect,
                     const gfx::Color& light, const gfx::Color& dark,
                     layout::Orientation orientation);

struct ScrollViewColors {
  gfx::Color base;
  LitColors groove;  // around the frames, with BorderStyle::fancy
  gfx::Color view_frame;
  gfx::Color bar_frame;
};
void draw_frames_of_scroll_view(gfx::Canvas& canvas, gfx::Rect& rect,
                                gfx::Rect vertical_scroll_bar_frame,
                                gfx::Rect horizontal_scroll_bar_frame,
                                const ScrollViewColors& colors,
                                BorderStyle border_style, BorderFlags borders);

// The tints of a slider's bar; the alphas are for ControlState::blend_frame.
struct SliderBarTints {
  LitColors blended_frame;
  float edge_light;
  float edge_shadow;
  float frame_light;
  float frame_shadow;
  float fill_light;
  float fill_shadow;
};
// A slider's bar with round ends.
void draw_round_slider_bar(gfx::Canvas& canvas, const gfx::Rect& rect,
                           const gfx::Color& base, gfx::Color fill_color,
                           const SliderBarTints& tints, ControlStateFlags flags,
                           layout::Orientation orientation);

struct TabColors {
  LitColors edge;
  LitColors frame;
  LitColors bevel;
  std::vector<gfx::GradientStop> fill;
};
// The gradient of a tab, from three pixels below its top on.
[[nodiscard]] PixelGradient tab_gradient(const gfx::Rect& rect,
                                         std::vector<gfx::GradientStop> stops);
// The active tab at the \a side of a view, with round corners there; \a rect
// has whole pixels.
void draw_round_tab(gfx::Canvas& canvas, gfx::Rect& rect,
                    const gfx::Color& base, const TabColors& colors,
                    float radius, BorderFlags borders, Border side);

}  // namespace ngui::look::details
