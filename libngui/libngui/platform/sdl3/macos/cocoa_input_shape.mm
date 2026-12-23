/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/macos/private/cocoa_input_shape.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/platform/sdl3/private/window_input_shape.hpp>
#include <libngui/private/foundation/frame_trace.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <format>
#include <vector>

#import <AppKit/AppKit.h>

namespace ngui::platform::details {

namespace {

// A window with parts that take the mouse; gone when the window is. Whether
// it ignores the mouse as decided last (-1 before the first decision): SDL
// sets ignoresMouseEvents back to NO at each movement the window hears, the
// key window also outside its frame, so the window's flag says nothing about
// a change of the decision.
struct Shape {
  __weak NSWindow* window;
  std::vector<gfx::Rect> input;
  int ignored = -1;
};

std::vector<Shape>& watched_shapes() {
  static std::vector<Shape> shapes;
  return shapes;
}

// Whether the mouse is in one of \a input of \a window.
bool mouse_in(NSWindow* window, const std::vector<gfx::Rect>& input) {
  const NSPoint mouse = [NSEvent mouseLocation];
  const NSRect content = [window contentRectForFrameRect:[window frame]];
  // in the content's points, the top left at 0, 0 (AppKit's y goes up)
  const double x = mouse.x - content.origin.x;
  const double y = content.origin.y + content.size.height - mouse.y;
  return std::ranges::any_of(input, [x, y](const gfx::Rect& rect) {
    return x >= rect.x0 && x < rect.x1 && y >= rect.y0 && y < rect.y1;
  });
}

// Each window takes the mouse where it is now if that is one of its parts.
// Not while a button is held: a drag that began in the window (resizing it
// at its corner, the window following the mouse late) stays with it, even
// where the mouse is over the shadow for a moment; the release updates.
void update() {
  std::vector<Shape>& shapes = watched_shapes();
  std::erase_if(shapes, [](const Shape& shape) { return shape.window == nil; });
  const bool pressed = [NSEvent pressedMouseButtons] != 0;
  for (Shape& shape : shapes) {
    NSWindow* window = shape.window;
    const BOOL ignore = mouse_in(window, shape.input) ? NO : YES;
    if (ignore == YES && pressed) {
      continue;
    }
    if (window.ignoresMouseEvents != ignore) {
      window.ignoresMouseEvents = ignore;
    }
    // traced only when the decision changes, not each time SDL undid it
    if (shape.ignored != (ignore == YES ? 1 : 0)) {
      shape.ignored = ignore == YES ? 1 : 0;
      if (ngui::details::frame_trace_on()) {
        const NSPoint mouse = [NSEvent mouseLocation];
        ngui::details::frame_trace(std::format("macOS: {} the mouse at screen ({}, {})",
                                               ignore == YES ? "ignores" : "takes", mouse.x,
                                               mouse.y));
      }
    }
  }
}

// update() after the event: SDL sets ignoresMouseEvents itself when a
// transparent window gets a mouse event (without a shape of SDL's to NO).
void update_after_event() {
  dispatch_async(dispatch_get_main_queue(), ^{
    update();
  });
}

// Follows the mouse: over the application's windows (a local monitor) and
// over the others' (a global one, which mouse movements need no permission
// for), since a window that ignores the mouse gets no more movements.
void monitor_mouse() {
  // for the process's life; removeMonitor: would need these objects
  static id monitors[2] = {nil, nil};
  if (monitors[0] != nil) {
    return;
  }
  // the releases too: after a drag the window may ignore the mouse again
  const NSEventMask mask = NSEventMaskMouseMoved | NSEventMaskLeftMouseDragged |
                           NSEventMaskRightMouseDragged | NSEventMaskOtherMouseDragged |
                           NSEventMaskLeftMouseUp | NSEventMaskRightMouseUp |
                           NSEventMaskOtherMouseUp;
  monitors[0] = [NSEvent addLocalMonitorForEventsMatchingMask:mask
                                                      handler:^NSEvent*(NSEvent* event) {
                                                        update_after_event();
                                                        return event;
                                                      }];
  monitors[1] = [NSEvent addGlobalMonitorForEventsMatchingMask:mask
                                                       handler:^(NSEvent*) {
                                                         update_after_event();
                                                       }];
}

}  // namespace

void set_input_shape_cocoa(std::uintptr_t handle, const std::vector<gfx::Rect>& input) {
  // the platform layer passes the NSWindow as an integer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  NSWindow* window = (__bridge NSWindow*)reinterpret_cast<void*>(handle);
  if (window == nil) {
    return;
  }
  std::vector<Shape>& shapes = watched_shapes();
  // a new shape keeps the last decision: the window's parts change at
  // each resize, the decision is traced only when it changes
  int ignored = -1;
  for (const Shape& shape : shapes) {
    if (shape.window == window) {
      ignored = shape.ignored;
    }
  }
  std::erase_if(shapes, [window](const Shape& shape) {
    return shape.window == nil || shape.window == window;
  });
  if (input.empty()) {
    window.ignoresMouseEvents = NO;
    return;
  }
  shapes.push_back({window, input, ignored});
  monitor_mouse();
  update();
}

bool set_native_input_shape(SDL_Window* window, const std::vector<gfx::Rect>& input) {
  void* const ns_window = SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                 SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  set_input_shape_cocoa(std::bit_cast<std::uintptr_t>(ns_window), input);
  return true;
}

void release_native_input_shapes() {}

}  // namespace ngui::platform::details
