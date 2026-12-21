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

// \a values as the data of a property of format 32, which Xlib takes as
// unsigned char* to an array of long.
template <typename T>
const unsigned char* property_data(const T* values) {
  static_assert(sizeof(T) == sizeof(long));
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const unsigned char*>(values);
}

// Data larger than this goes in pieces of this size (ICCCM's INCR, which
// a selection owner may use for any size; NewGUI: from 256 KiB, below what
// any X server takes in one request).
constexpr std::size_t incr_chunk = std::size_t{256} * 1024;

// The cursor of the desktop's theme with the first of \a names it has, else
// the cursor font's \a shape.
Cursor cursor_of(const Xlib& x, Display* display,
                 std::initializer_list<const char*> names, unsigned int shape) {
  if (x.load_cursor_named != nullptr) {
    for (const char* name : names) {
      if (const Cursor cursor = x.load_cursor_named(display, name);
          cursor != 0) {
        return cursor;
      }
    }
  }
  return x.create_font_cursor(display, shape);
}

// Shows the cursor of the drag's state while the button is down (\a again:
// also when it seems shown, after SDL set its own): copy over a target that
// takes it, no drop elsewhere. The window's cursor shows wherever the
// pointer is, the window holding the pointer (the press grabbed it).
void show_cursor(const Xlib& x, Drag& drag, bool again = false) {
  if (drag.released) {
    return;
  }
  const Cursor wanted = drag.target != 0 && drag.accepted ? drag.copy_cursor
                                                          : drag.no_drop_cursor;
  if (wanted == 0 || (wanted == drag.shown && !again)) {
    return;
  }
  (void)x.define_cursor(drag.display, drag.source, wanted);
  (void)x.flush(drag.display);
  drag.shown = wanted;
}

// SDL's cursor on the window again (it sets its cursor on every window).
void restore_cursor(Drag& drag) {
  if (drag.shown == 0) {
    return;
  }
  drag.shown = 0;
  (void)SDL_SetCursor(nullptr);
}

// The drag is over (\a window_gone: with its window): SDL's cursor back, the
// drag's cursors freed.
void end_drag(const Xlib& x, bool window_gone = false) {
  std::optional<Drag>& running = running_drag();
  if (!running.has_value()) {
    return;
  }
  Drag& drag = *running;
  if (!window_gone) {
    restore_cursor(drag);
  }
  for (const Cursor cursor : {drag.copy_cursor, drag.no_drop_cursor}) {
    if (cursor != 0) {
      (void)x.free_cursor(drag.display, cursor);
    }
  }
  running.reset();
}

// Adds the property changes of \a window to the events this connection
// takes of it, keeping the others (SDL's, on the application's own
// windows); whether they were added.
bool select_property_changes(const Xlib& x, Display* display, ::Window window) {
  XWindowAttributes attributes{};
  if (x.get_window_attributes(display, window, &attributes) == 0 ||
      (attributes.your_event_mask & PropertyChangeMask) != 0) {
    return false;
  }
  (void)x.select_input(display, window,
                       attributes.your_event_mask | PropertyChangeMask);
  return true;
}

// Takes the property changes of \a window out of the events this
// connection takes of it again, keeping the others.
void deselect_property_changes(const Xlib& x, Display* display,
                               ::Window window) {
  // the window may be gone
  const PeerErrorTrap trap(x, display);
  XWindowAttributes attributes{};
  if (x.get_window_attributes(display, window, &attributes) != 0) {
    (void)x.select_input(display, window,
                         attributes.your_event_mask & ~PropertyChangeMask);
  }
}

// The next piece of a transfer in pieces to \a transfer's requestor (after
// it deleted the last one), or the empty piece that ends it; whether it is
// done.
bool send_piece(const Xlib& x, const Drag& drag, Drag::Transfer& transfer) {
  const std::vector<std::byte>& bytes = drag.offered[transfer.type].second;
  const std::size_t size = std::min(incr_chunk, bytes.size() - transfer.offset);
  // the requestor may be gone; then the transfer is done
  PeerErrorTrap trap(x, drag.display);
  (void)x.change_property(drag.display, transfer.requestor, transfer.property,
                          drag.offered[transfer.type].first, 8, PropModeReplace,
                          ngui::details::byte_pointer<unsigned char>(
                              std::span(bytes).subspan(transfer.offset).data()),
                          static_cast<int>(size));
  const bool done = size == 0 || trap.failed();
  transfer.offset += size;
  return done;
}

// A message to the drag's target; false if the target is gone.
bool send_to(const Xlib& x, const Drag& drag, Atom type, long l1, long l2,
             long l3, long l4) {
  XEvent event =
      client_message(drag.display, drag.target, type,
                     {static_cast<long>(drag.source), l1, l2, l3, l4});
  PeerErrorTrap trap(x, drag.display);
  (void)x.send_event(drag.display, drag.target, False, NoEventMask, &event);
  return !trap.failed();
}

// The target is gone: the drag goes on without one.
void lose_target(Drag& drag) {
  drag.target = 0;
  drag.accepted = false;
  drag.waiting = false;
}

// Whether \a window is one of the application's own that takes no drops:
// a popup (the drag image, a tooltip, a menu). SDL makes all its windows
// XdndAware, but only the application's windows take drops (drop_targets).
// The drag image lies under the pointer when the drag leaves the
// application and is closed right then; as the target it was gone at the
// next message. Main thread.
bool own_without_drops(::Window window) {
  if (drop_targets().contains(window)) {
    return false;
  }
  int count = 0;
  SDL_Window** windows = SDL_GetWindows(&count);
  bool own = false;
  if (windows != nullptr) {
    own = std::ranges::any_of(
        std::span(windows, static_cast<std::size_t>(count)),
        [window](SDL_Window* sdl_window) {
          return std::cmp_equal(
              SDL_GetNumberProperty(SDL_GetWindowProperties(sdl_window),
                                    SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0),
              window);
        });
  }
  SDL_free(static_cast<void*>(windows));
  return own;
}

// The XDND version of \a window, 0 for a window that takes no drops.
long aware_of(const Xlib& x, const Drag& drag, ::Window window) {
  Atom type = None;
  int format = 0;
  unsigned long count = 0;
  unsigned long after = 0;
  unsigned char* data = nullptr;
  long version = 0;
  if (x.get_window_property(drag.display, window, drag.atoms.aware, 0, 1, False,
                            XA_ATOM, &type, &format, &count, &after,
                            &data) == Success &&
      data != nullptr && type == XA_ATOM && format == 32 && count == 1) {
    version = static_cast<long>(*property_values<Atom>(data));
  }
  if (data != nullptr) {
    x.free(data);
  }
  return version;
}

// The window under the point of the root window that takes drops (with
// XdndAware, the application's window inside the window manager's frame),
// and its version; none under an own window that takes no drops
// (own_without_drops()), or where a window went away while it was asked.
std::pair<::Window, long> target_at(const Xlib& x, const Drag& drag, int root_x,
                                    int root_y) {
  const ::Window root = x.root_window_of(drag.display);
  ::Window window = root;
  PeerErrorTrap trap(x, drag.display);
  for (int depth = 0; depth < 16; depth++) {
    int child_x = 0;
    int child_y = 0;
    ::Window child = 0;
    if ((x.translate_coordinates(drag.display, root, window, root_x, root_y,
                                 &child_x, &child_y, &child) == 0) ||
        child == 0) {
      break;
    }
    window = child;
    if (own_without_drops(window)) {
      break;
    }
    if (const long version = aware_of(x, drag, window); version >= 3) {
      if (trap.failed()) {
        break;
      }
      return {window, version};
    }
  }
  return {0, 0};
}

void send_position(const Xlib& x, Drag& drag) {
  if (!send_to(x, drag, drag.atoms.position, 0,
               (static_cast<long>(drag.root_x) << 16) | (drag.root_y & 0xffff),
               CurrentTime, static_cast<long>(drag.atoms.action_copy))) {
    lose_target(drag);
    return;
  }
  drag.waiting = true;
  drag.moved = false;
}

// The release: the drop where the target took it, else no drop.
void release(const Xlib& x, Drag& drag) {
  if (drag.target != 0 && drag.accepted) {
    // a target gone takes no drop
    if (send_to(x, drag, drag.atoms.drop, 0, CurrentTime, 0, 0)) {
      drag.dropped = true;
      return;
    }
  } else if (drag.target != 0) {
    (void)send_to(x, drag, drag.atoms.leave, 0, 0, 0, 0);
  }
  end_drag(x);
}

// Follows the pointer: the target under it hears of the drag, the release
// ends it.
void track(const Xlib& x, Drag& drag) {
  if (drag.dropped || drag.released) {
    return;
  }
  ::Window root = 0;
  ::Window child = 0;
  int window_x = 0;
  int window_y = 0;
  unsigned int buttons = 0;
  if (x.query_pointer(drag.display, x.root_window_of(drag.display), &root,
                      &child, &drag.root_x, &drag.root_y, &window_x, &window_y,
                      &buttons) == 0) {
    return;
  }
  const auto [target, version] = target_at(x, drag, drag.root_x, drag.root_y);
  if (target != drag.target) {
    if (drag.target != 0) {
      (void)send_to(x, drag, drag.atoms.leave, 0, 0, 0, 0);
    }
    drag.target = target;
    drag.version = std::min(version, 5L);
    drag.accepted = false;
    drag.waiting = false;
    // the types in XdndTypeList, so any number of them
    if (target != 0 && !send_to(x, drag, drag.atoms.enter,
                                (drag.version << 24) | 1, 0, 0, 0)) {
      lose_target(drag);
    }
  }
  if ((buttons & (Button1Mask | Button2Mask | Button3Mask)) == 0) {
    restore_cursor(drag);
    drag.released = true;
    // with a position on its way, its status decides
    if (!drag.waiting) {
      release(x, drag);
    }
    return;
  }
  show_cursor(x, drag);
  if (drag.target == 0) {
    return;
  }
  if (drag.waiting) {
    drag.moved = true;
  } else {
    send_position(x, drag);
  }
}

// The target's answers: XdndStatus and XdndFinished.
bool source_message_of(const Xlib& x, const XClientMessageEvent& message) {
  std::optional<Drag>& running = running_drag();
  if (!running.has_value() || message.window != running->source) {
    return false;
  }
  Drag& drag = *running;
  if (message.message_type == drag.atoms.status) {
    if (std::cmp_equal(client_longs(message)[0], drag.target)) {
      drag.accepted = (client_longs(message)[1] & 1) != 0;
      drag.waiting = false;
      show_cursor(x, drag);
      if (drag.released) {
        release(x, drag);
      } else if (drag.moved) {
        send_position(x, drag);
      }
    }
    return true;
  }
  if (message.message_type == drag.atoms.finished) {
    if (drag.dropped && std::cmp_equal(client_longs(message)[0], drag.target)) {
      end_drag(x);
    }
    return true;
  }
  return false;
}

// A request of the target for the data of a type.
bool request_of(const Xlib& x, const XSelectionRequestEvent& request) {
  std::optional<Drag>& running = running_drag();
  if (!running.has_value() || request.owner != running->source ||
      request.selection != running->atoms.selection) {
    return false;
  }
  Drag& drag = *running;
  // the requestor may be gone, and the property and the target are numbers
  // it sent
  const PeerErrorTrap trap(x, drag.display);
  const Atom property =
      request.property != None ? request.property : request.target;
  XEvent reply{};
  reply.xselection.type = SelectionNotify;
  reply.xselection.display = drag.display;
  reply.xselection.requestor = request.requestor;
  reply.xselection.selection = request.selection;
  reply.xselection.target = request.target;
  reply.xselection.time = request.time;
  reply.xselection.property = None;
  if (request.target == drag.atoms.targets) {
    std::vector<Atom> types = {drag.atoms.targets};
    for (const auto& [type, bytes] : drag.offered) {
      types.push_back(type);
    }
    (void)x.change_property(drag.display, request.requestor, property, XA_ATOM,
                            32, PropModeReplace, property_data(types.data()),
                            static_cast<int>(types.size()));
    reply.xselection.property = property;
  }
  for (std::size_t i = 0; i < drag.offered.size(); i++) {
    const auto& [type, bytes] = drag.offered[i];
    if (type != request.target) {
      continue;
    }
    if (bytes.size() > incr_chunk) {
      // in pieces: INCR with the size, then a piece each time the
      // requestor deleted the last one (property_of())
      const long size = static_cast<long>(bytes.size());
      const bool selected =
          select_property_changes(x, drag.display, request.requestor);
      (void)x.change_property(drag.display, request.requestor, property,
                              drag.atoms.incr, 32, PropModeReplace,
                              property_data(&size), 1);
      drag.transfers.push_back({request.requestor, property, i, 0, selected});
    } else {
      (void)x.change_property(
          drag.display, request.requestor, property, type, 8, PropModeReplace,
          ngui::details::byte_pointer<unsigned char>(bytes.data()),
          static_cast<int>(bytes.size()));
    }
    reply.xselection.property = property;
    break;
  }
  (void)x.send_event(drag.display, request.requestor, False, NoEventMask,
                     &reply);
  return true;
}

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

bool start_x11_drag(SDL_Window* window,
                    const std::vector<extension::DragItem>& items) {
  const Xlib* x = load_xlib();
  const SDL_PropertiesID properties = SDL_GetWindowProperties(window);
  auto* display = static_cast<Display*>(SDL_GetPointerProperty(
      properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
  const auto handle = static_cast<::Window>(
      SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  const auto found = drop_targets().find(handle);
  if (x == nullptr || display == nullptr || found == drop_targets().end()) {
    return false;
  }
  // a drag before it that never finished is given up
  if (std::optional<Drag>& running = running_drag();
      running.has_value() && running->target != 0 && !running->dropped) {
    (void)send_to(*x, *running, running->atoms.leave, 0, 0, 0, 0);
  }
  end_drag(*x);
  Drag drag(display, handle, found->second.atoms);
  for (const extension::DragItem& item : items) {
    if (item.type == "text/plain") {
      // UTF-8, under the names programs ask for
      for (const char* name :
           {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain"}) {
        drag.offered.emplace_back(x->intern_atom(display, name, False),
                                  item.data);
      }
      continue;
    }
    drag.offered.emplace_back(x->intern_atom(display, item.type.c_str(), False),
                              item.data);
  }
  if (drag.offered.empty()) {
    return false;
  }
  std::vector<Atom> types;
  types.reserve(drag.offered.size());
  for (const auto& [type, bytes] : drag.offered) {
    types.push_back(type);
  }
  (void)x->change_property(display, handle, drag.atoms.type_list, XA_ATOM, 32,
                           PropModeReplace, property_data(types.data()),
                           static_cast<int>(types.size()));
  (void)x->set_selection_owner(display, drag.atoms.selection, handle,
                               CurrentTime);
  // the names of the freedesktop cursor themes, then the cursor font's
  drag.copy_cursor = cursor_of(*x, display, {"dnd-copy", "copy"}, XC_plus);
  drag.no_drop_cursor = cursor_of(
      *x, display, {"dnd-no-drop", "no-drop", "not-allowed"}, XC_circle);
  track(*x, running_drag().emplace(std::move(drag)));
  return true;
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
