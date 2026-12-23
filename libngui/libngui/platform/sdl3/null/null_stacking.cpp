/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// No restacking of windows: Linux without Xlib's headers at build time.

#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>

#include <cstdint>

namespace ngui::platform::details {

bool can_restack(gfx::extension::NativeWindow::Kind /*kind*/) { return false; }

bool stack_behind(const gfx::extension::NativeWindow& /*window*/,
                  std::uintptr_t /*sibling*/) {
  return false;
}

}  // namespace ngui::platform::details
