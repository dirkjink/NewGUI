/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>

#include <cstdint>

#import <AppKit/AppKit.h>

namespace ngui::platform::details {

bool can_restack(gfx::extension::NativeWindow::Kind kind) {
  return kind == gfx::extension::NativeWindow::Kind::cocoa;
}

bool stack_behind(const gfx::extension::NativeWindow& window, std::uintptr_t sibling) {
  if (window.kind != gfx::extension::NativeWindow::Kind::cocoa) {
    return false;
  }
  // the platform layer passes the NSWindow as an integer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  NSWindow* own = (__bridge NSWindow*)reinterpret_cast<void*>(window.window);
  if (own == nil) {
    return false;
  }
  if (sibling == 0) {
    [own orderBack:nil];
    return true;
  }
  // the platform layer passes the NSWindow as an integer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  NSWindow* other = (__bridge NSWindow*)reinterpret_cast<void*>(sibling);
  if (other == nil) {
    return false;
  }
  [own orderWindow:NSWindowBelow relativeTo:[other windowNumber]];
  return true;
}

}  // namespace ngui::platform::details
