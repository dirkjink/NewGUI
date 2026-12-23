/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>

#include <vector>

namespace ngui::widgets::details {

// The screen \a where is on, as Haiku's inclusive BScreen::Frame(): the
// first screen if none contains it; without a platform a very large one.
// Used to place menus and tooltips.
inline gfx::Rect screen_frame_at(gfx::Point where) {
  gfx::Rect frame{0, 0, 65536, 65536};
  const ngui::details::PlatformUse use;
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
  return frame;
}

}  // namespace ngui::widgets::details
