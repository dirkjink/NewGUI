/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Xlib, loaded while the program runs: nothing here links it.

#include <libngui/private/foundation/function_symbol.hpp>
#include <libngui/private/foundation/library_symbols.hpp>

#include <dlfcn.h>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xlib.h>

namespace ngui::platform::details {

// The functions of Xlib that drag and drop (x11_drag_drop_state.hpp) and the
// windows (x11_windows.hpp) need, from the library SDL loaded too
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

// The functions, loaded once; nullptr without the library. Any thread.
inline const Xlib* load_xlib() {
  static const Xlib* const library = []() -> const Xlib* {
    static Xlib functions;
    return functions.load() ? &functions : nullptr;
  }();
  return library;
}

// x11_has_compositor() (x11_windows.hpp) for \a display.
bool is_composited(const Xlib& x, Display* display);

}  // namespace ngui::platform::details
