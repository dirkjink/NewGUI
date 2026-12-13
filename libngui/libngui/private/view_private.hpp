/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Messages between a view and its window that applications do not see.

#include <cstdint>

#include <libngui/message.hpp>
#include <libngui/view.hpp>

namespace ngui::details {

// View::delayed_invalidate(): the view is invalidated when it arrives; the
// window takes it before the view's message_received().
inline constexpr std::uint32_t delayed_invalidate = four_char_code("_DIV");

// Invalidates the descendants of \a view: they draw anew, as when the
// surface of a group around them changed (specification 18.11).
inline void invalidate_descendants(View& view) {
  for (std::int32_t i = 0; i < view.count_children(); i++) {
    View* child = view.child_at(i);
    child->invalidate();
    invalidate_descendants(*child);
  }
}

}  // namespace ngui::details
