/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// Restacking windows through the window system (BWindow::SendBehind()):
// SDL has no function for it. X11 in X11DragDrop.cpp (with the Xlib loaded
// there), Win32 in WinStacking.cpp, Cocoa in CocoaStacking.mm. Main thread
// only.


#include <cstdint>


namespace ngui::platform::sdl3 {


#ifdef NGUI_WITH_X11_DND
// Puts the X11 window \a window right below \a sibling, or below all with 0,
// as ICCCM asks (XReconfigureWMWindow: through the window manager if there
// is one). False without Xlib.
bool							StackBehindX11(void* display, std::uintptr_t window,
									std::uintptr_t sibling);
#endif

#ifdef _WIN32
// Puts the HWND \a window right behind \a sibling, or behind all with 0,
// without activating it.
bool							StackBehindWin32(std::uintptr_t window, std::uintptr_t sibling);
#endif

#ifdef __APPLE__
// Orders the NSWindow \a window right below \a sibling, or behind all with
// 0.
bool							StackBehindCocoa(std::uintptr_t window, std::uintptr_t sibling);
#endif


} // namespace ngui::platform::sdl3
