/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/private/screen_at.hpp>

namespace ngui::widgets::details {

// The frame of the screen \a where is on (screen_at()), as Haiku's
// BScreen::Frame(); without a platform a very large one. Used to place menus
// and tooltips.
inline gfx::Rect screen_frame_at(gfx::Point where) {
  const auto screen = ngui::details::screen_at(where);
  return screen.has_value() ? screen->frame : gfx::Rect{0, 0, 65536, 65536};
}

}  // namespace ngui::widgets::details
