/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The windows of X11 beside SDL: whether a compositing manager runs, and the
// order of the windows (window_stacking.hpp).

#include <libngui/platform/sdl3/linux/private/x11_windows.hpp>

#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>

#include <cstdint>
#include <string>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xlib.h>

// after NewGUI's other headers, as it includes Xlib's
#include <libngui/platform/sdl3/linux/private/xlib.hpp>

namespace ngui::platform::details {

bool is_composited(const Xlib& x, Display* display) {
  // Xwayland tells what it is by this extension (since 23.1)
  int opcode = 0;
  int event = 0;
  int error = 0;
  if (x.query_extension(display, "XWAYLAND", &opcode, &event, &error) != 0) {
    return true;
  }
  const std::string name =
      "_NET_WM_CM_S" + std::to_string(x.screen_of(display));
  return x.get_selection_owner(
             display, x.intern_atom(display, name.c_str(), False)) != None;
}

bool x11_has_compositor() {
  const Xlib* x = load_xlib();
  if (x == nullptr) {
    return false;
  }
  // a connection of its own: SDL's belongs to the main thread and may not
  // be open yet, and this runs on any thread
  Display* display = x->open_display(nullptr);
  if (display == nullptr) {
    return false;
  }
  const bool composited = is_composited(*x, display);
  (void)x->close_display(display);
  return composited;
}

bool can_restack(gfx::extension::NativeWindow::Kind kind) {
  return kind == gfx::extension::NativeWindow::Kind::x11;
}

bool stack_behind(const gfx::extension::NativeWindow& window,
                  std::uintptr_t sibling) {
  if (window.kind != gfx::extension::NativeWindow::Kind::x11) {
    return false;
  }
  const Xlib* x = load_xlib();
  auto* connection = static_cast<Display*>(window.display);
  if (x == nullptr || connection == nullptr || window.window == 0) {
    return false;
  }
  // ICCCM 4.1.5: the window manager restacks its frames; without one the
  // window itself moves
  XWindowChanges changes{};
  changes.stack_mode = Below;
  unsigned int mask = CWStackMode;
  if (sibling != 0) {
    changes.sibling = static_cast<::Window>(sibling);
    mask |= CWSibling;
  }
  const Status done =
      x->reconfigure_wm_window(connection, static_cast<::Window>(window.window),
                               x->screen_of(connection), mask, &changes);
  x->flush(connection);
  return done != 0;
}

}  // namespace ngui::platform::details
