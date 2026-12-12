/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <vector>

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <libngui/compat/private/rect.hpp>
#include <libngui/private/application_private.hpp>

namespace ngui::details {

// The screen \a where is on, as Haiku's inclusive BScreen::Frame(): the
// first screen if none contains it; without a platform a very large one.
// Used to place menus and tooltips.
inline compat::BRect screen_frame_at(gfx::Point where) {
  gfx::Rect frame{0, 0, 65536, 65536};
  const details::PlatformUse use;
  if (platform::extension::Platform* platform = use.get()) {
    const std::vector<platform::extension::DisplayInfo> displays =
        platform->displays();
    if (!displays.empty()) {
      frame = displays.front().frame;
    }
    for (const platform::extension::DisplayInfo& display : displays) {
      if (display.frame.contains(where)) {
        frame = display.frame;
        break;
      }
    }
  }
  return compat::BRect(frame.x0, frame.y0, frame.x1 - 1, frame.y1 - 1);
}

}  // namespace ngui::details
