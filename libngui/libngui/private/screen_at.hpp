/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/gfx/point.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>

#include <algorithm>
#include <optional>
#include <vector>

namespace ngui::details {

// The screen \a where is on; the primary one if it is on none or nullopt, the
// first if none is primary. nullopt without a platform or a screen: what then
// counts, and whether the system's panels do (DisplayInfo::usable), is up to
// the caller.
inline std::optional<platform::extension::DisplayInfo> screen_at(
    std::optional<gfx::Point> where) {
  using platform::extension::DisplayInfo;
  const PlatformUse use;
  if (use.get() == nullptr) {
    return std::nullopt;
  }
  const std::vector<DisplayInfo> screens = use.get()->displays();
  if (screens.empty()) {
    return std::nullopt;
  }
  auto found = where.has_value() ? std::ranges::find_if(
                                       screens,
                                       [&](const DisplayInfo& screen) {
                                         return screen.frame.contains(*where);
                                       })
                                 : screens.end();
  if (found == screens.end()) {
    found = std::ranges::find_if(screens, &DisplayInfo::primary);
  }
  return found != screens.end() ? *found : screens.front();
}

}  // namespace ngui::details
