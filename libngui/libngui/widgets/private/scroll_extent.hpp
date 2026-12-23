/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/private/view_private.hpp>
#include <libngui/widgets/scroll_bar.hpp>

#include <algorithm>

namespace ngui::widgets::details {

// Sets range and proportion of \a bar for \a content of which \a visible
// shows, both in pixels along the bar. Content that shows whole, also none,
// leaves nothing to scroll: the bar goes back to 0 and its proportion is 1.
// False if the bar is gone: a smaller range may move the value, and
// value_changed() may destroy the bar (ADR-150).
[[nodiscard]] inline bool set_scroll_extent(ScrollBar& bar, float visible,
                                            float content) {
  const ngui::details::ViewWatch watch(&bar);
  bar.set_range(0, std::max(content - visible, 0.0F));
  if (watch.destroyed()) {
    return false;
  }
  bar.set_proportion(content > visible ? visible / content : 1.0F);
  return true;
}

}  // namespace ngui::widgets::details
