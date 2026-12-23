/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Where a transparent window takes the mouse on Windows: SDL's shape
// (SDL_SetWindowShape()), as SDL's renderer does not show the window there.

#include <libngui/gfx/rect.hpp>
#include <libngui/platform/sdl3/private/window_input_shape.hpp>

#include <SDL3/SDL.h>

#include <vector>

namespace ngui::platform::details {

bool set_native_input_shape(SDL_Window* /*window*/,
                            const std::vector<gfx::Rect>& /*input*/) {
  return false;
}

void release_native_input_shapes() {}

}  // namespace ngui::platform::details
