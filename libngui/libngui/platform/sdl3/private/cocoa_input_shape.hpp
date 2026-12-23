/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Where a transparent window takes the mouse on macOS (specification
// 18.16): not through SDL_SetWindowShape(), which SDL's renderer also
// applies as a mask to what the window shows (SDL_RenderApplyWindowShape();
// under Cocoa the window's surface is a renderer's texture), so that a
// frame's shadow and a menu's were erased. Here the NSWindow ignores the
// mouse (ignoresMouseEvents) while the mouse is outside the given parts, so
// that clicks there reach what lies below. Main thread only.

#include <libngui/details/platform_config.hpp>
#include <libngui/gfx/rect.hpp>

#include <cstdint>
#include <vector>

namespace ngui::platform::details {

#if LIBNGUI_IS(OS_MACOS)
// The NSWindow \a window takes the mouse only in \a input (rectangles in
// points, the top left of its content at 0, 0); everywhere with \a input
// empty.
void set_input_shape_cocoa(std::uintptr_t window,
                           const std::vector<gfx::Rect>& input);
#endif

}  // namespace ngui::platform::details
