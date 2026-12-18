/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Where a transparent window takes the mouse on Linux (specification
// 18.16): not through SDL_SetWindowShape(), which SDL's renderer also
// applies as a mask to what the window shows (SDL_RenderApplyWindowShape();
// under Wayland the window's surface is always a renderer's texture, under
// X11 mostly), so that a frame's shadow was cut off a few pixels outside the
// frame. Here the window system is told directly: an input region of the
// wl_surface under Wayland, the X Shape extension's input shape under X11.
// The libraries are loaded with dlopen(), as SDL loads them. Main thread
// only.

#include <libngui/gfx/rect.hpp>

#include <cstdint>
#include <vector>

namespace ngui::platform::details {

#ifdef LIBNGUI_WITH_WAYLAND_INPUT_SHAPE
// The wl_surface \a surface of the wl_display \a display takes the mouse only
// in \a input (rectangles in the surface's coordinates); everywhere with
// \a input empty. Takes effect with the surface's next commit. False if
// libwayland-client or the compositor's wl_compositor is not there.
bool set_input_shape_wayland(void* display, void* surface,
                             const std::vector<gfx::Rect>& input);

// Destroys the wl_compositor set_input_shape_wayland() bound for each
// display, and its event queue: before the displays are closed (SDL_Quit()),
// so that nothing is left of them and a display opened later at the same
// address binds its own.
void release_wayland_compositors();
#endif

#ifdef LIBNGUI_WITH_X11_INPUT_SHAPE
// The X11 window \a window of \a display takes the mouse only in \a input
// (rectangles in pixels); everywhere with \a input empty. False if libXext
// or its Shape extension is not there.
bool set_input_shape_x11(void* display, std::uint64_t window,
                         const std::vector<gfx::Rect>& input);
#endif

}  // namespace ngui::platform::details
