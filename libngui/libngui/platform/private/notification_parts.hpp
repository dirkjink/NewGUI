/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the platforms' notifications (D-Bus, Windows, macOS) read of a
// NotificationSpec in the same way.

#include <libngui/platform/extension/platform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace ngui::platform::details {

// Under which name it is shown: its group, the application's without one.
inline const std::string& notification_sender(
    const extension::NotificationSpec& spec) {
  return spec.group.empty() ? spec.application : spec.group;
}

// Its progress in whole percent, 0 to 100; NaN is 0.
inline int notification_percent(const extension::NotificationSpec& spec) {
  const float progress =
      std::isnan(spec.progress) ? 0.0F : std::clamp(spec.progress, 0.0F, 1.0F);
  return static_cast<int>(std::lround(progress * 100));
}

// Its text, of a progress with the percent in a line of their own: for
// systems that show no bar.
inline std::string notification_text_with_percent(
    const extension::NotificationSpec& spec) {
  std::string text = spec.content;
  if (spec.kind == extension::NotificationSpec::Kind::progress) {
    text += (text.empty() ? "" : "\n") +
            std::to_string(notification_percent(spec)) + " %";
  }
  return text;
}

// Whether it has an icon whose bytes are those of its width and height.
inline bool has_notification_icon(const extension::NotificationSpec& spec) {
  return spec.icon_width > 0 && spec.icon_height > 0 &&
         spec.icon.size() / 4 / static_cast<std::size_t>(spec.icon_width) ==
             static_cast<std::size_t>(spec.icon_height) &&
         spec.icon.size() % (static_cast<std::size_t>(spec.icon_width) * 4) ==
             0;
}

}  // namespace ngui::platform::details
