/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Restacking windows through the window system (Window::send_behind()):
// SDL has no function for it. X11 in x11_drag_drop.cpp (with the Xlib loaded
// there), Win32 in win_stacking.cpp, Cocoa in cocoa_stacking.mm, elsewhere
// none (null_stacking.cpp); libngui/cmake/libngui-sdl3.cmake compiles one of
// them. Main thread only.

#include <libngui/gfx/extension/native_window.hpp>

#include <cstdint>

namespace ngui::platform::details {

/// Whether windows of \a kind can be restacked: X11 (as ICCCM asks, through
/// the window manager if there is one), Win32 (without activating the window)
/// or Cocoa, as this build has it.
[[nodiscard]] bool can_restack(gfx::extension::NativeWindow::Kind kind);

/// Puts \a window right behind the window with the handle \a sibling, or
/// behind all with 0; false if the window system refused or cannot restack
/// windows of its kind.
[[nodiscard]] bool stack_behind(const gfx::extension::NativeWindow& window,
                                std::uintptr_t sibling);

}  // namespace ngui::platform::details
