/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the event a view's window is handling says about the keyboard and
// the mouse: Haiku's modifiers() and the buttons of GetMouse(), which
// NewGUI reads from the event (Window::current_message()). Internal.

#include <libngui/app_defs.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

namespace ngui::details {

// The window's current message, or nullptr outside one or outside a window.
[[nodiscard]] inline const Message* current_event(const View& view) {
  return view.window() != nullptr ? view.window()->current_message() : nullptr;
}

// The modifier keys of the event \a view's window is handling; none outside
// an event.
[[nodiscard]] inline ModifierFlags current_modifiers(const View& view) {
  const Message* current = current_event(view);
  return current != nullptr ? modifiers_of(*current) : ModifierFlags{};
}

// The mouse buttons of that event; \a absent outside an event and for one
// without buttons.
[[nodiscard]] inline MouseButtons current_mouse_buttons(
    const View& view, MouseButtons absent = {}) {
  const Message* current = current_event(view);
  return current != nullptr ? mouse_buttons_of(*current, absent) : absent;
}

}  // namespace ngui::details
