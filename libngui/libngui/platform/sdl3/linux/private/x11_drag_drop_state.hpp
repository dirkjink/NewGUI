/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#pragma once

// What the parts of NewGUI's XDND share: x11_drag_drop.cpp with SDL's
// event hook and the entry points, x11_drop_target.cpp, which takes
// drops, and x11_drag_source.cpp, which drags out of the application.
// The Xlib functions, the error trap, the atoms, the windows that take
// drops and the drag out. Main thread, as all of XDND here.

#include <libngui/gfx/point.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/linux/private/xdnd_data.hpp>
#include <libngui/private/foundation/function_symbol.hpp>
#include <libngui/private/foundation/library_symbols.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <dlfcn.h>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xlib.h>

namespace ngui::platform::details {

// A client message of format 32, as XDND sends them, with \a values as its
// data. Xlib's data is a C union of bytes, shorts and longs.
inline XEvent client_message(Display* display, ::Window window, Atom type,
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
inline std::span<const long, 5> client_longs(
    const XClientMessageEvent& message) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  return message.data.l;
}

// The most data of one type a drop takes, in one piece or in pieces; a
// type with more is left out of the drop (another program must not make
// the application allocate what it likes).
inline constexpr std::size_t max_drop_data = std::size_t{64} * 1024 * 1024;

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
  Bool (*query_extension)(Display*, const char*, int*, int*, int*) = nullptr;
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
    ngui::details::SymbolBinder bind(library);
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
    bind(query_extension, "XQueryExtension");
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
    return bind.complete();
  }
};

inline const Xlib* load_xlib() {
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
  static int trap(Display* /* display*/, XErrorEvent* /* error*/) noexcept {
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
        incr(x.intern_atom(display, "INCR", False)),
        aware(x.intern_atom(display, "XdndAware", False)),
        targets(x.intern_atom(display, "TARGETS", False)) {}
};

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
  WantedTypes pending;
  std::vector<extension::DragItem> items;
  Time time = CurrentTime;
  // SDL_GetTicks() when the source last sent something of the data
  // (give_up_silent_peers())
  Uint64 heard = 0;
  // the data of the type asked for coming in pieces (INCR), and the
  // pieces so far
  bool incremental = false;
  IncomingPieces incoming{max_drop_data};
  // Where the source puts the data: each request names the next of these
  // properties, so that what a source sends for an earlier request, after its
  // drop was given up, is not taken for the data asked for now. They are
  // made as they are needed and used in turn: an answer would have to be
  // max_properties requests late to be mistaken.
  static constexpr std::size_t max_properties = 64;
  std::vector<Atom> properties;
  std::size_t next_property = 0;
  Atom property = None;  // of the last request

  // Whether \a atom is a property a source was asked to put data into.
  [[nodiscard]] bool asked_with(Atom atom) const {
    return std::ranges::find(properties, atom) != properties.end();
  }

  // Whether \a atom is the property of the data being waited for.
  [[nodiscard]] bool waits_for(Atom atom) const {
    return !pending.empty() && atom == property;
  }
};

inline std::map<::Window, Target>& drop_targets() {
  static std::map<::Window, Target> value;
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
  // SDL_GetTicks() of the release and of what the target last sent since
  // (give_up_silent_peers())
  Uint64 heard = 0;
  int root_x = 0;
  int root_y = 0;
  // the cursors while the button is down: over a target that takes the
  // drag, elsewhere; the one shown on the window
  ::Cursor copy_cursor = 0;
  ::Cursor no_drop_cursor = 0;
  ::Cursor shown = 0;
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

inline std::optional<Drag>& running_drag() {
  static std::optional<Drag> value;
  return value;
}

// x11_drop_target.cpp
void client_message_of(const Xlib& x, const XClientMessageEvent& message,
                       Target& target);
void selection_of(const Xlib& x, const XSelectionEvent& selection,
                  Target& target);
void piece_of(const Xlib& x, const XPropertyEvent& property, Target& target);
// Deletes data for a request that nobody waits for any more. A source that
// sends in pieces gets on by that, to the end of its transfer.
void drop_late_data(const Xlib& x, const Target& target, ::Window ours,
                    Atom property);

// x11_drag_source.cpp
void show_cursor(const Xlib& x, Drag& drag, bool again = false);
void end_drag(const Xlib& x, bool window_gone = false);
void deselect_property_changes(const Xlib& x, Display* display,
                               ::Window window);
bool send_piece(const Xlib& x, const Drag& drag, Drag::Transfer& transfer);
void track(const Xlib& x, Drag& drag);
bool source_message_of(const Xlib& x, const XClientMessageEvent& message);
bool request_of(const Xlib& x, const XSelectionRequestEvent& request);

// x11_drag_drop.cpp, SDL's X11 event hook
// How long another program may be silent, in milliseconds, before NewGUI gives
// up on it: the source of a drop while its data comes, the target of a
// released drag that has not said whether it takes it. The time GTK gives a
// selection. A target that took the drop may ask its user first before it
// says that it is done: the time GTK gives that.
inline constexpr Uint64 peer_silence = 30'000;
inline constexpr Uint64 drop_silence = 300'000;

// x11_has_compositor() for \a display.
bool is_composited(const Xlib& x, Display* display);

// Ends the drops and the drag whose other program has been silent for longer
// than that, as of \a now (SDL_GetTicks()); whether any still waits. Main
// thread.
bool give_up_silent_peers(const Xlib& x, Uint64 now);

// Gives up on a source that stopped sending the data of a drop: the view
// hears the end of the drag, the source that nothing was taken.
void give_up_drop(const Xlib& x, ::Window ours, Target& target);

// Asks give_up_silent_peers() every second until nothing waits any more.
// Called when a wait begins. Main thread.
void watch_peers();

bool SDLCALL hook(void* /* userdata*/, XEvent* event) noexcept;

}  // namespace ngui::platform::details
