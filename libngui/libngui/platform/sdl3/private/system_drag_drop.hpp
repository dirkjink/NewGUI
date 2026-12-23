/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Drag and drop with other programs, with all the data of a drop, which
// SDL does not offer (it drops files and text only, and drags nothing out):
// OLE on Windows (ole_drag_drop.cpp), the dragging pasteboard on macOS
// (cocoa_drag_drop.mm), XDND under X11 (the x11_*.cpp files), elsewhere
// neither (null_drag_drop.cpp). libngui/cmake/libngui-sdl3.cmake compiles one
// of them. Main thread only.

#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace ngui::platform::details {

/// Lets the window of \a state (not a popup) take drops with all their data
/// and drag out where the system lets it, and keeps what it registered in
/// state.guarded.system_drops (nullptr where it cannot). The data comes as a
/// DropPayload in an SDL event of \a event_type on macOS and X11, as messages
/// to state.guarded.target on Windows, where a drag of our own holds up SDL's
/// queue (ADR-078). At the window's creation, after state.guarded.native,
/// before \a state is shared.
void accept_system_drops(WindowState& state, std::uint32_t event_type);

/// Takes the window of \a state out again, before it is destroyed; under
/// state.lock.
void forget_system_drops(WindowState& state);

/// Starts a drag of \a items from the window of \a state, which takes drops
/// (state.guarded.system_drops), with the mouse button down; the release then
/// goes to state.guarded.target as usual. Takes state.lock itself.
void start_system_drag(const std::shared_ptr<WindowState>& state,
                       const std::vector<extension::DragItem>& items);

/// Shows the cursor of a drag out again after SDL set its own on the
/// windows (X11); nothing elsewhere or without a drag.
void show_system_drag_cursor();

}  // namespace ngui::platform::details
