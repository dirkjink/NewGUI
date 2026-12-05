/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// How far a transparent window may rise above the menu bar on macOS
// (specification 18.16): AppKit keeps a window's frame below the menu bar
// (-[NSWindow constrainFrameRect:toScreen:]); a frame of NewGUI's draws a
// shadow above its title bar inside the window, so the title bar stopped
// that far below the menu bar. The window may rise by the shadow's height,
// so that its visible top reaches the menu bar as a native window's does.
// Main thread only.


#include <cstdint>


namespace ngui::platform::sdl3 {


#ifdef __APPLE__
// The NSWindow \a window may rise above the screen's visible area by \a top
// points (the space above its frame's visible top); 0 keeps AppKit's limit.
void							SetFrameTopCocoa(std::uintptr_t window, float top);
#endif


} // namespace ngui::platform::sdl3
