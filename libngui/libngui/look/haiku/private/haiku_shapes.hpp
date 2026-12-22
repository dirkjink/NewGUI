/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the frames, round corners, gradients and colors that the looks
 * Haiku and Flat draw their controls with.
 */
#pragma once

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/private/pixel_drawing.hpp>

#include <cstdint>
#include <vector>

namespace ngui::look::details {

// The two colors of an edge that light from the left top falls on.
struct LitColors {
  gfx::Color left_top;
  gfx::Color right_bottom;
};

struct SideColors {
  gfx::Color left;
  gfx::Color top;
  gfx::Color right;
  gfx::Color bottom;
};

// A frame one pixel wide on each of \a borders; \a rect is what is left.
void draw_frame(gfx::Canvas& canvas, gfx::Rect& rect, const LitColors& colors,
                BorderFlags borders);
void draw_frame(gfx::Canvas& canvas, gfx::Rect& rect, const gfx::Color& color,
                BorderFlags borders);
void draw_frame(gfx::Canvas& canvas, gfx::Rect& rect, const SideColors& colors,
                BorderFlags borders);
// The same with the pixels at the right top and the left bottom in \a corners.
void draw_frame_with_corners(gfx::Canvas& canvas, gfx::Rect& rect,
                             const SideColors& colors,
                             const gfx::Color& corners, BorderFlags borders);
// A shadow two pixels wide at the left and the top, for something pressed.
void draw_pressed_bevel(gfx::Canvas& canvas, gfx::Rect& rect,
                        const LitColors& colors, BorderFlags borders);
// The outline of \a rect with round corners.
void stroke_round_rect(gfx::Canvas& canvas, const gfx::Rect& rect, float radius,
                       const gfx::Color& color);

enum class Corner : std::uint8_t {
  left_top,
  right_top,
  left_bottom,
  right_bottom,
};

// A round corner and the box that it takes.
struct RoundCorner {
  Corner corner;
  gfx::Rect box;
};

// The box at \a corner of \a rect for a corner with \a radius.
[[nodiscard]] RoundCorner round_corner(const gfx::Rect& rect, Corner corner,
                                       float radius);
// The corners of \a rect with a radius whose sides are both among \a borders,
// for a shape that lies \a inset pixels within the one with \a radii.
[[nodiscard]] std::vector<RoundCorner> round_corners(const gfx::Rect& rect,
                                                     const gfx::Radii& radii,
                                                     BorderFlags borders,
                                                     float inset);
// What is left of \a corner within a frame of \a width pixels.
[[nodiscard]] RoundCorner within(const RoundCorner& corner, float width);

// The frame of a round corner on \a background: two lines, \a edge outside and
// \a frame inside.
void draw_corner_frame(gfx::Canvas& canvas, const RoundCorner& corner,
                       const gfx::Color& background, const LitColors& edge,
                       const LitColors& frame);
// The inside of a round corner: a line \a bevel around \a gradient.
void fill_corner(gfx::Canvas& canvas, const RoundCorner& corner,
                 const LitColors& bevel, const PixelGradient& gradient);
// The line around fill_corner(), under it.
void draw_corner_outline(gfx::Canvas& canvas, const RoundCorner& corner,
                         const LitColors& colors);

// The tints of a glossy gradient: a step in its middle.
struct GlossTints {
  float first;
  float before_middle;
  float after_middle;
  float last;
};
// \a tints for a control that is disabled or under the mouse.
[[nodiscard]] GlossTints in_state(GlossTints tints, ControlStateFlags flags);

// A gradient over \a rect, across a bar that lies in \a orientation: from the
// top down for a horizontal one, from the left to the right for a vertical one.
[[nodiscard]] PixelGradient gradient_across(const gfx::Rect& rect,
                                            const gfx::Color& first,
                                            const gfx::Color& last,
                                            layout::Orientation orientation);
// The same between two tints of \a base.
[[nodiscard]] PixelGradient tinted_gradient(const gfx::Rect& rect,
                                            const gfx::Color& base,
                                            float first_tint, float last_tint,
                                            layout::Orientation orientation);
[[nodiscard]] PixelGradient glossy_gradient(const gfx::Rect& rect,
                                            const gfx::Color& base,
                                            const GlossTints& tints,
                                            layout::Orientation orientation);

// The outermost line of a control on \a base: dark at the left and the top, so
// that the control lies in a groove.
[[nodiscard]] LitColors edge_colors(const gfx::Color& base,
                                    ControlStateFlags flags);

// Whether a button is drawn without frame and bevel: a flat one that is
// neither activated nor under the mouse or focused.
[[nodiscard]] bool is_drawn_flat(ControlStateFlags flags);

}  // namespace ngui::look::details
