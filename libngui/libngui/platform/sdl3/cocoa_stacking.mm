/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/private/window_stacking.hpp>

#import <AppKit/AppKit.h>

namespace ngui::platform::details {

bool stack_behind_cocoa(std::uintptr_t window, std::uintptr_t sibling) {
  // the platform layer passes the NSWindow as an integer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  NSWindow* own = (__bridge NSWindow*)reinterpret_cast<void*>(window);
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
