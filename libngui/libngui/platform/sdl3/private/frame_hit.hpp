/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// SDL's hit test for the frames NewGUI draws (BWindowFrames::Look): what the
// window system does with a press on a point of the window, from the frame's
// layout. A window system that places windows itself (Wayland) moves and
// resizes them only this way.

#include <SDL3/SDL.h>

#include <libngui/platform/extension/platform.hpp>

namespace ngui::platform::details {

/*! What a press at \a where (window coordinates) does in a window with
    \a layout: the first area containing it, Normal outside them. */
inline SDL_HitTestResult hit_of(const extension::WindowFrameLayout& layout,
                                gfx::Point where) {
  for (const extension::WindowFrameArea& area : layout.areas) {
    if (!area.rect.Contains(where)) {
      continue;
    }
    switch (area.hit) {
      case extension::WindowFrameHit::normal:
        return SDL_HITTEST_NORMAL;
      case extension::WindowFrameHit::move:
        return SDL_HITTEST_DRAGGABLE;
      case extension::WindowFrameHit::resize_left:
        return SDL_HITTEST_RESIZE_LEFT;
      case extension::WindowFrameHit::resize_right:
        return SDL_HITTEST_RESIZE_RIGHT;
      case extension::WindowFrameHit::resize_top:
        return SDL_HITTEST_RESIZE_TOP;
      case extension::WindowFrameHit::resize_bottom:
        return SDL_HITTEST_RESIZE_BOTTOM;
      case extension::WindowFrameHit::resize_top_left:
        return SDL_HITTEST_RESIZE_TOPLEFT;
      case extension::WindowFrameHit::resize_top_right:
        return SDL_HITTEST_RESIZE_TOPRIGHT;
      case extension::WindowFrameHit::resize_bottom_left:
        return SDL_HITTEST_RESIZE_BOTTOMLEFT;
      case extension::WindowFrameHit::resize_bottom_right:
        return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
    }
  }
  return SDL_HITTEST_NORMAL;
}

}  // namespace ngui::platform::details
