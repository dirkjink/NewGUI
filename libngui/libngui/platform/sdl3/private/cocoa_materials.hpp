/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Materials behind a transparent window on macOS (specification 18.20):
// NSGlassEffectViews (or NSVisualEffectViews) below SDL's view in the
// window's content view, blending what lies behind the window, so that a
// menu is blurred glass as macOS's are. Main thread only.

#include <libngui/details/platform_config.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <cstdint>
#include <vector>

namespace ngui::platform::details {

#if LIBNGUI_IS(OS_MACOS)
// The NSWindow \a window shows \a areas (window coordinates in points, the
// top left of its content at 0, 0) behind its pixels; none for \a areas
// empty.
void set_materials_cocoa(std::uintptr_t window,
                         const std::vector<extension::MaterialArea>& areas);
#endif

}  // namespace ngui::platform::details
