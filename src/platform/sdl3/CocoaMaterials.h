/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// Materials behind a transparent window on macOS (specification 18.20):
// NSVisualEffectViews below SDL's view in the window's content view, blending
// what lies behind the window, so that a menu is blurred glass as macOS's
// are; the window system casts the window's shadow while there are any.
// Main thread only.


#include <cstdint>
#include <vector>

#include <ngui/platform/Platform.h>


namespace ngui::platform::sdl3 {


#ifdef __APPLE__
// The NSWindow \a window shows \a areas (window coordinates in points, the
// top left of its content at 0, 0) behind its pixels; none for \a areas
// empty.
void							SetMaterialsCocoa(std::uintptr_t window,
									const std::vector<MaterialArea>& areas);
#endif


} // namespace ngui::platform::sdl3
