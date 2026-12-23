/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/linux/private/x11_drag_drop.hpp>

#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_drag_drop.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xlib.h>

// after NewGUI's other headers, as it includes Xlib's
#include <libngui/platform/sdl3/linux/private/x11_drag_drop_state.hpp>

namespace ngui::platform::details {

namespace {

// A property change of a transfer: data for a drop, being taken or given up,
// or the deletion of the last piece sent to a target; whether it was one.
bool property_of(const Xlib& x, const XPropertyEvent& property) {
  const auto found = drop_targets().find(property.window);
  if (found != drop_targets().end() && property.state == PropertyNewValue &&
      found->second.asked_with(property.atom)) {
    Target& target = found->second;
    if (!target.waits_for(property.atom)) {
      drop_late_data(x, target, property.window, property.atom);
    } else if (target.incremental) {
      piece_of(x, property, target);
    }
    // else the data asked for: its SelectionNotify follows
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
    drag.heard = SDL_GetTicks();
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

// The timer that asks for the silent peers while something waits for one;
// main thread.
SDL_TimerID& peer_timer() {
  static SDL_TimerID value = 0;
  return value;
}

// On the main thread, once a second while the timer runs.
void SDLCALL check_peers(void* /* userdata*/) noexcept {
  const Xlib* x = load_xlib();
  if (peer_timer() != 0 &&
      (x == nullptr || !give_up_silent_peers(*x, SDL_GetTicks()))) {
    (void)SDL_RemoveTimer(peer_timer());
    peer_timer() = 0;
  }
}

}  // namespace

bool give_up_silent_peers(const Xlib& x, Uint64 now) {
  bool waiting = false;
  for (auto& [window, target] : drop_targets()) {
    if (target.pending.empty()) {
      continue;
    }
    if (now - target.heard > peer_silence) {
      give_up_drop(x, window, target);
    } else {
      waiting = true;
    }
  }
  const std::optional<Drag>& running = running_drag();
  if (running.has_value() && running->released) {
    if (now - running->heard >
        (running->dropped ? drop_silence : peer_silence)) {
      end_drag(x);
    } else {
      waiting = true;
    }
  }
  return waiting;
}

void watch_peers() {
  if (peer_timer() != 0) {
    return;
  }
  // on SDL's timer thread: the check goes to the main thread, and wakes it
  peer_timer() = SDL_AddTimer(
      1000,
      [](void* /* userdata*/, SDL_TimerID /* timer*/,
         Uint32 interval) noexcept -> Uint32 {
        (void)SDL_RunOnMainThread(&check_peers, nullptr, false);
        return interval;
      },
      nullptr);
}

namespace {

// The source's answer to a request for the data of a drop; whether it was one.
bool answer_of(const Xlib& x, const XSelectionEvent& answer) {
  const auto found = drop_targets().find(answer.requestor);
  if (found == drop_targets().end()) {
    return false;
  }
  Target& target = found->second;
  // SDL's requests are for other selections (the clipboard)
  if (answer.selection != target.atoms.selection ||
      (answer.property != None && !target.asked_with(answer.property))) {
    return false;
  }
  if (answer.property != None && !target.waits_for(answer.property)) {
    drop_late_data(x, target, answer.requestor, answer.property);
    return true;
  }
  // A refusal names no property: one for an earlier drop is known by its type
  // or by the time, which is that of the request (ICCCM 2.2).
  const bool late = target.pending.empty() ||
                    answer.target != target.pending.front().first ||
                    (answer.property == None && answer.time != CurrentTime &&
                     target.time != CurrentTime && answer.time != target.time);
  // a second answer while the pieces of the first come is none
  if (!late && !target.incremental) {
    selection_of(x, answer, target);
  }
  return true;
}

}  // namespace

// SDL's X11 event hook: the XDND messages of the windows that take drops,
// the data they asked for, and the drag out of the application; everything
// else goes on to SDL.
bool SDLCALL hook(void* /* userdata*/, XEvent* event) noexcept {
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
    return !answer_of(*x, event->xselection);
  }
  return true;
}

void forget_x11_drops(SDL_Window* window) {
  const auto handle = static_cast<::Window>(SDL_GetNumberProperty(
      SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  drop_targets().erase(handle);
  if (drop_targets().empty() && peer_timer() != 0) {
    // SDL may end now, and the timer with it
    (void)SDL_RemoveTimer(peer_timer());
    peer_timer() = 0;
  }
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

void accept_system_drops(WindowState& state, std::uint32_t event_type) {
  state.guarded.system_drops =
      state.guarded.native.kind == gfx::extension::NativeWindow::Kind::x11 &&
              accept_x11_drops(state.guarded.window, event_type)
          ? state.guarded.window
          : nullptr;
}

void forget_system_drops(WindowState& state) {
  if (state.guarded.system_drops == nullptr) {
    return;
  }
  forget_x11_drops(state.guarded.window);
  state.guarded.system_drops = nullptr;
}

void start_system_drag(const std::shared_ptr<WindowState>& state,
                       const std::vector<extension::DragItem>& items) {
  // XDND from the window, following the pointer while SDL keeps it grabbed;
  // the release comes to the window as usual
  SDL_Window* window = nullptr;
  {
    const std::scoped_lock lock(state->lock);
    window = state->guarded.window;
  }
  if (window != nullptr) {
    (void)start_x11_drag(window, items);
  }
}

void show_system_drag_cursor() { show_x11_drag_cursor(); }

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
