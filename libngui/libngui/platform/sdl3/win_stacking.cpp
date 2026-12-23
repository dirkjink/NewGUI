/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>

#include <cstdint>

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>

namespace ngui::platform::details {

bool can_restack(gfx::extension::NativeWindow::Kind kind) {
  return kind == gfx::extension::NativeWindow::Kind::win32;
}

bool stack_behind(const gfx::extension::NativeWindow& window,
                  std::uintptr_t sibling) {
  if (window.kind != gfx::extension::NativeWindow::Kind::win32) {
    return false;
  }
  // SetWindowPos() puts a window after (behind) the one it is given
  // the platform layer passes the HWND as an integer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const HWND after =
      sibling != 0 ? reinterpret_cast<HWND>(sibling) : HWND_BOTTOM;
  return SetWindowPos(
             // the platform layer passes the HWND as an integer
             // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
             reinterpret_cast<HWND>(window.window), after, 0, 0, 0, 0,
             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER) != 0;
}

}  // namespace ngui::platform::details
