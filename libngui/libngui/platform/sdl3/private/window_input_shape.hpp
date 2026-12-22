/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Where a transparent window takes the mouse (specification 18.16), told to
// the window system directly where SDL's renderer would also mask the window
// with SDL's shape: on macOS (cocoa_input_shape.mm), under Wayland and X11
// (linux_input_shape.cpp); elsewhere SDL's shape does it
// (null_input_shape.cpp). libngui/cmake/libngui-sdl3.cmake compiles one of
// them. Main thread only.

#include <libngui/gfx/rect.hpp>

#include <SDL3/SDL.h>

#include <vector>

namespace ngui::platform::details {

/// Tells the window system that \a window takes the mouse only in \a input
/// (rectangles in points, the top left of its content at 0, 0), everywhere
/// with \a input empty. False where SDL_SetWindowShape() is to do it; true
/// where the window system is asked, also where this build cannot ask it (no
/// headers then): the window takes the mouse everywhere there, but keeps its
/// shadow.
[[nodiscard]] bool set_native_input_shape(SDL_Window* window,
                                          const std::vector<gfx::Rect>& input);

/// Releases what set_native_input_shape() keeps for the displays: before
/// SDL_Quit() closes them.
void release_native_input_shapes();

}  // namespace ngui::platform::details
