/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// No drag and drop with other programs: Linux without Xlib's headers at build
// time (SDL's drops of files and text stay).

#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_drag_drop.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace ngui::platform::details {

void accept_system_drops(WindowState& state, std::uint32_t /*event_type*/) {
  state.guarded.system_drops = nullptr;
}

void forget_system_drops(WindowState& state) {
  state.guarded.system_drops = nullptr;
}

void start_system_drag(const std::shared_ptr<WindowState>& /*state*/,
                       const std::vector<extension::DragItem>& /*items*/) {}

void show_system_drag_cursor() {}

}  // namespace ngui::platform::details
