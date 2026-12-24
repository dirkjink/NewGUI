/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/view.hpp>
#include <libngui/window.hpp>

namespace ngui::widgets::details {

// Whether \a view shows that it has the focus: it has it, and its window is
// the active one.
inline bool has_active_focus(const View& view) {
  return view.is_focus() && view.window() != nullptr &&
         view.window()->is_active();
}

}  // namespace ngui::widgets::details
