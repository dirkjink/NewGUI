/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the frames and surfaces that the controls of the look Flat have
 * in common.
 */
#pragma once

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>

namespace ngui::look::details {

constexpr float flat_radius = 3;

// The frame of a button, menu field or text control.
void draw_flat_frame(DrawContext& context, gfx::Rect& rect,
                     const gfx::Radii& radii, const gfx::Color& base,
                     const gfx::Color& background, ControlStateFlags flags,
                     BorderFlags borders);

// The surface of a button or of the thumb of a scroll bar.
void fill_flat_button(DrawContext& context, gfx::Rect& rect,
                      const gfx::Radii& radii, const gfx::Color& base,
                      bool popup_indicator, ControlStateFlags flags,
                      BorderFlags borders, layout::Orientation orientation);

// The inside of a menu field, or of the field or the indicator in it.
void fill_flat_menu_field(gfx::Canvas& canvas, gfx::Rect& rect,
                          const gfx::Radii& radii, const gfx::Color& base,
                          ControlStateFlags flags, BorderFlags borders);

// The marker of a pop-up menu, in the color of the text of menus.
void draw_flat_marker(DrawContext& context, const gfx::Rect& indicator);

}  // namespace ngui::look::details
