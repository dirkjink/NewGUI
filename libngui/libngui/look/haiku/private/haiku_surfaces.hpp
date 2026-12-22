/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), what the buttons and the menu fields of the look Haiku have in
 * common.
 */
#pragma once

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/private/pixel_drawing.hpp>

namespace ngui::look::details {

// The frame of a button or menu field on \a base; an activated one swaps light
// and shadow.
[[nodiscard]] LitColors frame_colors(const DrawContext& context,
                                     const gfx::Color& base,
                                     ControlStateFlags flags);

// The bevel within the frame of a button.
[[nodiscard]] LitColors bevel_colors(const gfx::Color& base,
                                     ControlStateFlags flags);

// The surface of a button or menu field.
[[nodiscard]] PixelGradient haiku_button_gradient(
    const gfx::Rect& rect, const gfx::Color& base, ControlStateFlags flags,
    layout::Orientation orientation);

// The inside of a menu field, or of the field or the indicator in it.
void fill_haiku_menu_field(DrawContext& context, gfx::Rect& rect,
                           const gfx::Radii& radii, const gfx::Color& base,
                           ControlStateFlags flags, BorderFlags borders);

}  // namespace ngui::look::details
