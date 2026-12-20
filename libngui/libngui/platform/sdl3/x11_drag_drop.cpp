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

namespace ngui::platform::details {

namespace {

// A client message of format 32, as XDND sends them, with \a values as its
// data. Xlib's data is a C union of bytes, shorts and longs.
XEvent client_message(Display* display, ::Window window, Atom type,
                      const std::array<long, 5>& values) {
  XEvent event{};
  event.xclient.type = ClientMessage;
  event.xclient.display = display;
  event.xclient.window = window;
  event.xclient.message_type = type;
  event.xclient.format = 32;
  // Xlib's C union has no other access, and format 32 says that l is the
  // member in use.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  std::ranges::copy(values, std::begin(event.xclient.data.l));
  return event;
}

// The data of a client message of format 32 (XDND's): its five longs.
std::span<const long, 5> client_longs(const XClientMessageEvent& message) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  return message.data.l;
}

// \a values as the data of a property of format 32, which Xlib takes as
// unsigned char* to an array of long.
template <typename T>
const unsigned char* property_data(const T* values) {
  static_assert(sizeof(T) == sizeof(long));
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const unsigned char*>(values);
}

// The data of a property of format 32, which Xlib gives as an array of
// long, as values of \a T, which has the size of long (Atom, Window).
template <typename T>
const T* property_values(const unsigned char* data) {
  static_assert(sizeof(T) == sizeof(long));
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const T*>(data);
}

// The functions of Xlib XDND needs, from the library SDL loaded too
// (libX11.so.6).
struct Xlib {
  void* library = nullptr;
  Atom (*intern_atom)(Display*, const char*, Bool) = nullptr;
  char* (*get_atom_name)(Display*, Atom) = nullptr;
  int (*free)(void*) = nullptr;
  int (*get_window_property)(Display*, ::Window, Atom, long, long, Bool, Atom,
                             Atom*, int*, unsigned long*, unsigned long*,
                             unsigned char**) = nullptr;
  Status (*send_event)(Display*, ::Window, Bool, long, XEvent*) = nullptr;
  int (*convert_selection)(Display*, Atom, Atom, Atom, ::Window,
                           Time) = nullptr;
  Bool (*translate_coordinates)(Display*, ::Window, ::Window, int, int, int*,
                                int*, ::Window*) = nullptr;
  ::Window (*root_window_of)(Display*) = nullptr;
  int (*flush)(Display*) = nullptr;
  int (*set_selection_owner)(Display*, Atom, ::Window, Time) = nullptr;
  ::Window (*get_selection_owner)(Display*, Atom) = nullptr;
  Display* (*open_display)(const char*) = nullptr;
  int (*close_display)(Display*) = nullptr;
  int (*screen_of)(Display*) = nullptr;
  int (*change_property)(Display*, ::Window, Atom, Atom, int, int,
                         const unsigned char*, int) = nullptr;
  int (*delete_property)(Display*, ::Window, Atom) = nullptr;
  Bool (*query_pointer)(Display*, ::Window, ::Window*, ::Window*, int*, int*,
                        int*, int*, unsigned int*) = nullptr;
  int (*select_input)(Display*, ::Window, long) = nullptr;
  Status (*get_window_attributes)(Display*, ::Window,
                                  XWindowAttributes*) = nullptr;
  int (*define_cursor)(Display*, ::Window, Cursor) = nullptr;
  Cursor (*create_font_cursor)(Display*, unsigned int) = nullptr;
  int (*free_cursor)(Display*, Cursor) = nullptr;
  // restacking (window_stacking.hpp)
  Status (*reconfigure_wm_window)(Display*, ::Window, int, unsigned int,
                                  XWindowChanges*) = nullptr;
  // the cursors of the desktop's theme by name, if libXcursor is there
  void* cursor_library = nullptr;
  Cursor (*load_cursor_named)(Display*, const char*) = nullptr;
  XErrorHandler (*set_error_handler)(XErrorHandler) = nullptr;
  int (*sync)(Display*, Bool) = nullptr;

  bool load() {
    library = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
      return false;
    }
    bool complete = true;
    const auto bind = [&](auto& function, const char* name) {
      void* symbol = dlsym(library, name);
      complete = complete && symbol != nullptr;
      function = ngui::details::function_from_symbol<
          std::remove_reference_t<decltype(function)>>(symbol);
    };
    bind(intern_atom, "XInternAtom");
    bind(get_atom_name, "XGetAtomName");
    bind(free, "XFree");
    bind(get_window_property, "XGetWindowProperty");
    bind(send_event, "XSendEvent");
    bind(convert_selection, "XConvertSelection");
    bind(translate_coordinates, "XTranslateCoordinates");
    bind(root_window_of, "XDefaultRootWindow");
    bind(flush, "XFlush");
    bind(set_selection_owner, "XSetSelectionOwner");
    bind(get_selection_owner, "XGetSelectionOwner");
    bind(open_display, "XOpenDisplay");
    bind(close_display, "XCloseDisplay");
    bind(screen_of, "XDefaultScreen");
    bind(change_property, "XChangeProperty");
    bind(delete_property, "XDeleteProperty");
    bind(query_pointer, "XQueryPointer");
    bind(select_input, "XSelectInput");
    bind(get_window_attributes, "XGetWindowAttributes");
    bind(define_cursor, "XDefineCursor");
    bind(create_font_cursor, "XCreateFontCursor");
    bind(free_cursor, "XFreeCursor");
    bind(reconfigure_wm_window, "XReconfigureWMWindow");
    bind(set_error_handler, "XSetErrorHandler");
    bind(sync, "XSync");
    cursor_library = dlopen("libXcursor.so.1", RTLD_NOW | RTLD_LOCAL);
    if (cursor_library != nullptr) {
      load_cursor_named = ngui::details::function_from_symbol<Cursor (*)(
          Display*, const char*)>(
          dlsym(cursor_library, "XcursorLibraryLoadCursor"));
    }
    return complete;
  }
};

const Xlib* load_xlib() {
  static const Xlib* const library = []() -> const Xlib* {
    static Xlib functions;
    return functions.load() ? &functions : nullptr;
  }();
  return library;
}

// Absorbs the X errors of the requests made while it lives. XDND talks to
// other programs with the windows, atoms and properties they name, and any
// of them may be gone or made up by the time a request reaches the server
// (a program closing during a drag, a faulty one): a window gives BadWindow,
// a number that is no atom BadAtom, data the server cannot take BadAlloc.
// Xlib's default handler ends the program on any error, so every request
// with something of another program in it runs inside a trap. The trap hides
// no error of SDL's requests: it takes the errors still on their way before
// it is set and before it goes, and only XDND makes requests meanwhile. Main
// thread, as all of XDND here.
class PeerErrorTrap {
 public:
  PeerErrorTrap(const Xlib& x, Display* display) : x_(x), display_(display) {
    (void)x_.sync(display_, False);
    error_seen = false;
    // The handler is set after the sync.
    // NOLINTNEXTLINE(cppcoreguidelines-prefer-member-initializer)
    previous_ = x_.set_error_handler(&trap);
  }

  ~PeerErrorTrap() {
    (void)x_.sync(display_, False);
    (void)x_.set_error_handler(previous_);
  }

  PeerErrorTrap(const PeerErrorTrap&) = delete;
  PeerErrorTrap& operator=(const PeerErrorTrap&) = delete;
  PeerErrorTrap(PeerErrorTrap&&) = delete;
  PeerErrorTrap& operator=(PeerErrorTrap&&) = delete;

  // Whether a request since the trap was set met an error (after a round
  // trip, which brings the errors): its window, atom or property is gone or
  // never was.
  bool failed() {
    (void)x_.sync(display_, False);
    return error_seen;
  }

 private:
  static int trap(Display* /* display*/, XErrorEvent* /* error*/) {
    error_seen = true;
    return 0;
  }

  static inline bool error_seen = false;

  const Xlib& x_;
  Display* display_;
  XErrorHandler previous_ = nullptr;
};

// The atoms of XDND on a display.
struct Atoms {
  Atom enter;
  Atom position;
  Atom status;
  Atom leave;
  Atom drop;
  Atom finished;
  Atom selection;
  Atom type_list;
  Atom action_copy;
  Atom utf8_string;
  Atom property;  // where the source puts the data for NewGUI
  Atom incr;
  Atom aware;
  Atom targets;

  Atoms(const Xlib& x, Display* display)
      : enter(x.intern_atom(display, "XdndEnter", False)),
        position(x.intern_atom(display, "XdndPosition", False)),
        status(x.intern_atom(display, "XdndStatus", False)),
        leave(x.intern_atom(display, "XdndLeave", False)),
        drop(x.intern_atom(display, "XdndDrop", False)),
        finished(x.intern_atom(display, "XdndFinished", False)),
        selection(x.intern_atom(display, "XdndSelection", False)),
        type_list(x.intern_atom(display, "XdndTypeList", False)),
        action_copy(x.intern_atom(display, "XdndActionCopy", False)),
        utf8_string(x.intern_atom(display, "UTF8_STRING", False)),
        property(x.intern_atom(display, "NGUI_XDND", False)),
        incr(x.intern_atom(display, "INCR", False)),
        aware(x.intern_atom(display, "XdndAware", False)),
        targets(x.intern_atom(display, "TARGETS", False)) {}
};

// Data larger than this goes in pieces of this size (ICCCM's INCR, which
// a selection owner may use for any size; NewGUI: from 256 KiB, below what
// any X server takes in one request).
constexpr std::size_t incr_chunk = std::size_t{256} * 1024;

// The most data of one type a drop takes, in one piece or in pieces; a
// type with more is left out of the drop (another program must not make
// the application allocate what it likes).
constexpr std::size_t max_drop_data = std::size_t{64} * 1024 * 1024;

// A window that takes drops, and the drop it is taking.
struct Target {
  Target(SDL_Window* window, Display* connection, const Atoms& interned)
      : sdl(window),
        id(SDL_GetWindowID(window)),
        display(connection),
        atoms(interned) {}

  SDL_Window* sdl;
  SDL_WindowID id;
  Display* display;
  // interned when the window comes: a new connection of SDL may have the
  // old one's address, after the X server forgot the old atoms
  Atoms atoms;
  ::Window source = 0;
  std::vector<Atom> offered;
  bool begun = false;
  gfx::Point where{};
  // while the data comes: the types still to ask for, with their MIME
  // types, and what came
  std::deque<std::pair<Atom, std::string>> pending;
  std::vector<extension::DragItem> items;
  Time time = CurrentTime;
  // the data of the type asked for coming in pieces (INCR), and the
  // pieces so far; refused: more than max_drop_data came, the rest is
  // taken and dropped until the source ends the transfer
  bool incremental = false;
  bool refused = false;
  std::vector<std::byte> incoming;
};

std::map<::Window, Target>& drop_targets() {
  static std::map<::Window, Target> value;
  return value;
}
std::uint32_t& drop_event() {
  static std::uint32_t value = 0;
  return value;
}
bool& hook_installed() {
  static bool value = false;
  return value;
}

// A drag out of the application: NewGUI's window is the XDND source and
// owns XdndSelection; the drop target under the pointer, as far as known.
struct Drag {
  Drag(Display* connection, ::Window window, const Atoms& interned)
      : display(connection), source(window), atoms(interned) {}

  Display* display;
  ::Window source;
  Atoms atoms;
  // the data by type offered (several text types for text/plain)
  std::vector<std::pair<Atom, std::vector<std::byte>>> offered;
  ::Window target = 0;
  long version = 0;
  bool accepted = false;
  // a position sent, its XdndStatus not here yet
  bool waiting = false;
  bool moved = false;
  bool released = false;
  bool dropped = false;
  int root_x = 0;
  int root_y = 0;
  // the cursors while the button is down: over a target that takes the
  // drag, elsewhere; the one shown on the window
  Cursor copy_cursor = 0;
  Cursor no_drop_cursor = 0;
  Cursor shown = 0;
  // data going to a target in pieces (INCR): which type, how far, and
  // whether the requestor's property changes were selected for it
  struct Transfer {
    ::Window requestor;
    Atom property;
    std::size_t type;  // index into offered
    std::size_t offset;
    bool selected;
  };
  std::vector<Transfer> transfers;
};

std::optional<Drag>& running_drag() {
  static std::optional<Drag> value;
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
  if (name == "UTF8_STRING" || name.starts_with("text/plain")) {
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
  SDL_Event event{};
  event.type = drop_event();
  event.user.windowID = target.id;
  auto payload = std::make_unique<DropPayload>(
      DropPayload{.items = std::move(target.items), .where = target.where});
  event.user.data1 = payload.get();
  if (SDL_PushEvent(&event)) {
    // the platform takes it back from SDL's queue
    (void)payload.release();
  }
  // XdndFinished: accepted in l[1], the action in l[2]
  send(x, target, ours, atoms.finished, any ? 1 : 0, 0,
       any ? static_cast<long>(atoms.action_copy) : 0);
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

}  // namespace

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
