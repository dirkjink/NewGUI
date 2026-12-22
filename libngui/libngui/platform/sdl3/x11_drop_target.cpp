/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of NewGUI's XDND that takes drops: the windows that take them,
// the messages of a drag coming in, and its data, in one piece or in
// pieces. The other parts are in x11_drag_drop.cpp and
// x11_drag_source.cpp.

#include <libngui/gfx/point.hpp>
#include <libngui/platform/sdl3/private/drop_payload.hpp>
#include <libngui/platform/sdl3/private/x11_drag_drop.hpp>
#include <libngui/private/byte_view.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>

// after NewGUI's other headers, as it includes Xlib's
#include <libngui/platform/sdl3/private/x11_drag_drop_state.hpp>

namespace ngui::platform::details {

namespace {

// The most data of one type a drop takes, in one piece or in pieces; a
// type with more is left out of the drop (another program must not make
// the application allocate what it likes).
constexpr std::size_t max_drop_data = std::size_t{64} * 1024 * 1024;

std::uint32_t& drop_event() {
  static std::uint32_t value = 0;
  return value;
}
bool& hook_installed() {
  static bool value = false;
  return value;
}

std::string name_of(const Xlib& x, Display* display, Atom atom) {
  char* name = x.get_atom_name(display, atom);
  std::string result = name != nullptr ? name : "";
  if (name != nullptr) {
    x.free(name);
  }
  return result;
}

// The MIME type of an offered type, empty for one without.
std::string mime_of(const std::string& name) {
  // with parameters or without; "text/plain-x" is another type
  if (name == "UTF8_STRING" || name == "text/plain" ||
      name.starts_with("text/plain;")) {
    return "text/plain";
  }
  if (name.find('/') != std::string::npos) {
    return name.substr(0, name.find(';'));
  }
  return {};
}

void push(std::uint32_t type, const Target& target) {
  SDL_Event event{};
  event.type = type;
  event.drop.windowID = target.id;
  event.drop.x = target.where.x;
  event.drop.y = target.where.y;
  (void)SDL_PushEvent(&event);
}

void send(const Xlib& x, const Target& target, ::Window ours, Atom type,
          long l1, long l4, long l2 = 0) {
  XEvent event = client_message(target.display, target.source, type,
                                {static_cast<long>(ours), l1, l2, 0, l4});
  // the source may be gone
  const PeerErrorTrap trap(x, target.display);
  (void)x.send_event(target.display, target.source, False, NoEventMask, &event);
}

// The drop is over: the data in SDL's queue, the source told.
void finish(const Xlib& x, ::Window ours, Target& target) {
  const Atoms& atoms = target.atoms;
  const bool any = !target.items.empty();
  bool queued = false;
  SDL_Event event{};
  event.type = drop_event();
  event.user.windowID = target.id;
  auto payload = std::make_unique<DropPayload>(
      DropPayload{.items = std::move(target.items), .where = target.where});
  event.user.data1 = payload.get();
  if (SDL_PushEvent(&event)) {
    // the platform takes it back from SDL's queue
    (void)payload.release();
    queued = true;
  }
  // XdndFinished: accepted in l[1], the action in l[2]; not accepted if SDL's
  // queue took no more
  const bool accepted = any && queued;
  send(x, target, ours, atoms.finished, accepted ? 1 : 0, 0,
       accepted ? static_cast<long>(atoms.action_copy) : 0);
  target.source = 0;
  target.begun = false;
  target.items.clear();
  target.pending.clear();
}

// Forgets the data of the drop being taken, and that it comes in pieces.
void forget_data(Target& target) {
  target.items.clear();
  target.pending.clear();
  target.incremental = false;
  target.refused = false;
  std::vector<std::byte>().swap(target.incoming);
}

// Asks the source for the next type, or finishes. The type's atom is one
// the server named (on_drop()), the window and the property are NewGUI's:
// the request meets no X error.
void request_next(const Xlib& x, ::Window ours, Target& target) {
  if (target.pending.empty()) {
    finish(x, ours, target);
    return;
  }
  const Atoms& atoms = target.atoms;
  target.heard = SDL_GetTicks();
  watch_peers();
  (void)x.convert_selection(target.display, atoms.selection,
                            target.pending.front().first, atoms.property, ours,
                            target.time);
  (void)x.flush(target.display);
}

// The types the source offers in its XdndTypeList, which it has for more
// than three.
void read_type_list(const Xlib& x, Target& target) {
  const Atoms& atoms = target.atoms;
  // more than three types: in XdndTypeList of the source, which
  // may be gone
  const PeerErrorTrap trap(x, target.display);
  Atom type = None;
  int format = 0;
  unsigned long count = 0;
  unsigned long after = 0;
  unsigned char* data = nullptr;
  // Xlib gives 32-bit data as an array of long, other formats as
  // bytes or shorts
  if (x.get_window_property(target.display, target.source, atoms.type_list, 0,
                            1024, False, XA_ATOM, &type, &format, &count,
                            &after, &data) == Success &&
      data != nullptr && type == XA_ATOM && format == 32) {
    const std::span<const Atom> list(property_values<Atom>(data), count);
    target.offered.assign(list.begin(), list.end());
  }
  if (data != nullptr) {
    x.free(data);
  }
}

// XdndEnter: a drag comes in, with the types its source offers.
void on_enter(const Xlib& x, const XClientMessageEvent& message,
              Target& target) {
  // a drop whose data has not all come is given up: its source stopped
  // sending it (or the user drags anew before it came); kept, its state
  // took the next drops' data and held off their leaves
  if (!target.pending.empty()) {
    push(SDL_EVENT_DROP_COMPLETE, target);
    forget_data(target);
  }
  target.source = static_cast<::Window>(client_longs(message)[0]);
  target.offered.clear();
  target.begun = false;
  if ((client_longs(message)[1] & 1) != 0) {
    read_type_list(x, target);
  } else {
    // up to three types in l[2] to l[4]
    for (const long type : client_longs(message).subspan<2>()) {
      if (type != 0) {
        target.offered.push_back(static_cast<Atom>(type));
      }
    }
  }
}

// XdndPosition: the drag moves over the window.
void on_position(const Xlib& x, const XClientMessageEvent& message,
                 Target& target) {
  const Atoms& atoms = target.atoms;
  const ::Window ours = message.window;
  const int root_x =
      static_cast<int>((client_longs(message)[2] >> 16) & 0xffff);
  const int root_y = static_cast<int>(client_longs(message)[2] & 0xffff);
  int x0 = 0;
  int y0 = 0;
  ::Window child = 0;
  (void)x.translate_coordinates(target.display,
                                x.root_window_of(target.display), ours, root_x,
                                root_y, &x0, &y0, &child);
  const float density = SDL_GetWindowPixelDensity(target.sdl);
  const float scale = density > 0 ? density : 1;
  target.where = {static_cast<float>(x0) / scale,
                  static_cast<float>(y0) / scale};
  if (!target.begun) {
    target.begun = true;
    push(SDL_EVENT_DROP_BEGIN, target);
  }
  push(SDL_EVENT_DROP_POSITION, target);
  // accepted, as a copy; positions wanted anywhere in the window
  send(x, target, ours, atoms.status, 1 | 2,
       static_cast<long>(atoms.action_copy));
}

// XdndLeave: the drag left the window without a drop.
void on_leave(Target& target) {
  // not while the drop's data comes: Mutter, which hands drags of
  // Wayland programs to X11 windows, sends XdndLeave right after
  // XdndDrop (drag_grab_release() ends its grab, and that leaves the
  // window); ending the drop here dropped the data on its way, and
  // nothing arrived
  if (!target.pending.empty()) {
    return;
  }
  push(SDL_EVENT_DROP_COMPLETE, target);
  target.source = 0;
  target.begun = false;
}

// XdndDrop: the drag ends here; its data is asked for type by type.
void on_drop(const Xlib& x, const XClientMessageEvent& message,
             Target& target) {
  const Atoms& atoms = target.atoms;
  const ::Window ours = message.window;
  target.time = static_cast<Time>(client_longs(message)[2]);
  forget_data(target);
  // each MIME type once, in the source's order; text as UTF-8 where
  // the source offers it
  {
    // the types are numbers the source sent: one that is no atom has no
    // name (BadAtom, absorbed) and is left out like a type without a MIME
    // type
    const PeerErrorTrap trap(x, target.display);
    for (const Atom atom : target.offered) {
      const std::string name = name_of(x, target.display, atom);
      const std::string mime = mime_of(name);
      if (mime.empty()) {
        continue;
      }
      const bool utf8 =
          atom == atoms.utf8_string || name.find("utf-8") != std::string::npos;
      bool known = false;
      for (auto& [other, other_mime] : target.pending) {
        if (other_mime != mime) {
          continue;
        }
        known = true;
        if (utf8) {
          other = atom;
        }
      }
      if (!known) {
        target.pending.emplace_back(atom, mime);
      }
    }
  }
  request_next(x, ours, target);
}

}  // namespace

void client_message_of(const Xlib& x, const XClientMessageEvent& message,
                       Target& target) {
  const Atoms& atoms = target.atoms;
  if (message.message_type == atoms.enter) {
    on_enter(x, message, target);
    return;
  }
  if (std::cmp_not_equal(client_longs(message)[0], target.source)) {
    return;
  }
  if (message.message_type == atoms.position) {
    on_position(x, message, target);
    return;
  }
  if (message.message_type == atoms.leave) {
    on_leave(target);
    return;
  }
  if (message.message_type == atoms.drop) {
    on_drop(x, message, target);
  }
}

void selection_of(const Xlib& x, const XSelectionEvent& selection,
                  Target& target) {
  if (target.source == 0 || target.pending.empty()) {
    return;
  }
  const Atoms& atoms = target.atoms;
  if (selection.property != None) {
    Atom type = None;
    int format = 0;
    unsigned long count = 0;
    unsigned long after = 0;
    unsigned char* data = nullptr;
    const bool read = x.get_window_property(
                          target.display, selection.requestor, atoms.property,
                          0, max_drop_data / 4, True, AnyPropertyType, &type,
                          &format, &count, &after, &data) == Success;
    if (read && type == atoms.incr) {
      // the data comes in pieces: deleting the property (done by the
      // read) asks for each, an empty one ends it (piece_of())
      if (data != nullptr) {
        x.free(data);
      }
      target.incremental = true;
      target.heard = SDL_GetTicks();
      target.refused = false;
      target.incoming.clear();
      return;
    }
    // more than max_drop_data: the type is left out, not cut short (the
    // read deletes the property only when it took all of it)
    if (read && after > 0) {
      (void)x.delete_property(target.display, selection.requestor,
                              atoms.property);
    }
    if (read && data != nullptr && format == 8 && after == 0) {
      const std::span<const std::byte> bytes(
          ngui::details::byte_pointer<std::byte>(data), count);
      target.items.push_back(
          {target.pending.front().second,
           std::vector<std::byte>(bytes.begin(), bytes.end())});
    }
    if (data != nullptr) {
      x.free(data);
    }
  }
  target.pending.pop_front();
  request_next(x, selection.requestor, target);
}

// A piece of data coming in pieces (INCR): appended, or with an empty one
// the type done and the next asked for. Beyond max_drop_data in all, the
// pieces so far are freed and the rest is taken without keeping it, so
// that the source still ends the transfer; the type is left out.
void piece_of(const Xlib& x, const XPropertyEvent& property, Target& target) {
  const Atoms& atoms = target.atoms;
  Atom type = None;
  int format = 0;
  unsigned long count = 0;
  unsigned long after = 0;
  unsigned char* data = nullptr;
  if (x.get_window_property(target.display, property.window, atoms.property, 0,
                            max_drop_data / 4, True, AnyPropertyType, &type,
                            &format, &count, &after, &data) != Success) {
    return;
  }
  target.heard = SDL_GetTicks();
  if (count > 0 && data != nullptr && format == 8 && !target.refused) {
    if (after > 0 || count > max_drop_data - target.incoming.size()) {
      target.refused = true;
      std::vector<std::byte>().swap(target.incoming);
    } else {
      const std::span<const std::byte> bytes(
          ngui::details::byte_pointer<std::byte>(data), count);
      target.incoming.insert(target.incoming.end(), bytes.begin(), bytes.end());
    }
  }
  if (data != nullptr) {
    x.free(data);
  }
  // the read deletes the property, which asks for the next piece, only
  // when it took all of it
  if (after > 0) {
    (void)x.delete_property(target.display, property.window, atoms.property);
    (void)x.flush(target.display);
  }
  if (count > 0 || after > 0) {
    return;
  }
  target.incremental = false;
  if (!target.pending.empty()) {
    if (!target.refused) {
      target.items.push_back(
          {target.pending.front().second, std::move(target.incoming)});
    }
    target.pending.pop_front();
  }
  target.refused = false;
  target.incoming.clear();
  request_next(x, property.window, target);
}

void give_up_drop(const Xlib& x, ::Window ours, Target& target) {
  push(SDL_EVENT_DROP_COMPLETE, target);
  send(x, target, ours, target.atoms.finished, 0, 0);
  forget_data(target);
  target.source = 0;
  target.begun = false;
}

bool accept_x11_drops(SDL_Window* window, std::uint32_t event_type) {
  if (load_xlib() == nullptr) {
    return false;
  }
  const SDL_PropertiesID properties = SDL_GetWindowProperties(window);
  auto* display = static_cast<Display*>(SDL_GetPointerProperty(
      properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
  const auto handle = static_cast<::Window>(
      SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  if (display == nullptr || handle == 0) {
    return false;
  }
  drop_event() = event_type;
  drop_targets().insert_or_assign(
      handle, Target(window, display, Atoms(*load_xlib(), display)));
  // the property changes of data coming in pieces (INCR), besides what SDL
  // asked for
  XWindowAttributes attributes{};
  if (load_xlib()->get_window_attributes(display, handle, &attributes) != 0 &&
      (attributes.your_event_mask & PropertyChangeMask) == 0) {
    (void)load_xlib()->select_input(
        display, handle, attributes.your_event_mask | PropertyChangeMask);
  }
  if (!hook_installed()) {
    hook_installed() = true;
    SDL_SetX11EventHook(&hook, nullptr);
  }
  return true;
}

}  // namespace ngui::platform::details
