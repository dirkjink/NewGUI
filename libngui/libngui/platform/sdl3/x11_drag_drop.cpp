/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/private/x11_drag_drop.hpp>

#include <libngui/gfx/point.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/drop_payload.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/function_symbol.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <dlfcn.h>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/cursorfont.h>

// after NewGUI's other headers, as it includes Xlib's
#include <libngui/platform/sdl3/private/x11_drag_drop_state.hpp>

namespace ngui::platform::details {

namespace {

// A property change for a transfer in pieces (INCR): a piece for a drop
// being taken, or the deletion of the last piece sent to a target; whether
// it was one.
bool property_of(const Xlib& x, const XPropertyEvent& property) {
  const auto found = drop_targets().find(property.window);
  if (found != drop_targets().end() && found->second.incremental &&
      property.atom == found->second.atoms.property &&
      property.state == PropertyNewValue) {
    piece_of(x, property, found->second);
    return true;
  }
  std::optional<Drag>& running = running_drag();
  if (!running.has_value() || property.state != PropertyDelete) {
    return false;
  }
  Drag& drag = *running;
  for (auto transfer = drag.transfers.begin(); transfer != drag.transfers.end();
       ++transfer) {
    if (transfer->requestor != property.window ||
        transfer->property != property.atom) {
      continue;
    }
    if (send_piece(x, drag, *transfer)) {
      // done: no more property events of that window, unless they were
      // taken before or another transfer to it still needs them
      const ::Window requestor = transfer->requestor;
      const bool selected = transfer->selected;
      drag.transfers.erase(transfer);
      if (selected) {
        const auto other = std::ranges::find(drag.transfers, requestor,
                                             &Drag::Transfer::requestor);
        if (other != drag.transfers.end()) {
          other->selected = true;
        } else {
          deselect_property_changes(x, drag.display, requestor);
        }
      }
    }
    return true;
  }
  return false;
}

}  // namespace

// SDL's X11 event hook: the XDND messages of the windows that take drops,
// the data they asked for, and the drag out of the application; everything
// else goes on to SDL.
bool SDLCALL hook(void* /* userdata*/, XEvent* event) {
  const Xlib* x = load_xlib();
  if (x == nullptr) {
    return true;
  }
  // the pointer of a drag out, whichever event moved or released it
  // (core or XInput 2)
  if (std::optional<Drag>& running = running_drag();
      running.has_value() &&
      (event->type == MotionNotify || event->type == ButtonRelease ||
       event->type == GenericEvent)) {
    track(*x, *running);
  }
  if (event->type == SelectionRequest) {
    return !request_of(*x, event->xselectionrequest);
  }
  if (event->type == PropertyNotify) {
    return !property_of(*x, event->xproperty);
  }
  if (event->type == ClientMessage) {
    if (source_message_of(*x, event->xclient)) {
      return false;
    }
    const auto found = drop_targets().find(event->xclient.window);
    if (found == drop_targets().end()) {
      return true;
    }
    const Atoms& atoms = found->second.atoms;
    const Atom type = event->xclient.message_type;
    if (type != atoms.enter && type != atoms.position && type != atoms.leave &&
        type != atoms.drop) {
      return true;
    }
    client_message_of(*x, event->xclient, found->second);
    return false;
  }
  if (event->type == SelectionNotify) {
    // only the answers to the requests of a drop being taken
    const auto found = drop_targets().find(event->xselection.requestor);
    if (found == drop_targets().end() || found->second.pending.empty()) {
      return true;
    }
    if (event->xselection.property != None &&
        event->xselection.property != found->second.atoms.property) {
      return true;
    }
    selection_of(*x, event->xselection, found->second);
    return false;
  }
  return true;
}

void forget_x11_drops(SDL_Window* window) {
  const auto handle = static_cast<::Window>(SDL_GetNumberProperty(
      SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  drop_targets().erase(handle);
  const std::optional<Drag>& running = running_drag();
  if (const Xlib* x = load_xlib();
      x != nullptr && running.has_value() && running->source == handle) {
    end_drag(*x, true);
  }
}

void show_x11_drag_cursor() {
  std::optional<Drag>& running = running_drag();
  if (const Xlib* x = load_xlib(); x != nullptr && running.has_value()) {
    show_cursor(*x, *running, true);
  }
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
  const std::string name =
      "_NET_WM_CM_S" + std::to_string(x->screen_of(display));
  const bool composited =
      x->get_selection_owner(
          display, x->intern_atom(display, name.c_str(), False)) != None;
  (void)x->close_display(display);
  return composited;
}

bool stack_behind_x11(void* display, std::uintptr_t window,
                      std::uintptr_t sibling) {
  const Xlib* x = load_xlib();
  auto* connection = static_cast<Display*>(display);
  if (x == nullptr || connection == nullptr || window == 0) {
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
      x->reconfigure_wm_window(connection, static_cast<::Window>(window),
                               x->screen_of(connection), mask, &changes);
  x->flush(connection);
  return done != 0;
}

}  // namespace ngui::platform::details
