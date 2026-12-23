/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Drag & drop with other applications on X11, through XDND: SDL
// takes only files and text there, and drags nothing out. NewGUI handles
// the XDND messages of its windows itself (SDL's X11 event hook; SDL does
// not see them). As the target it asks the source for every type it offers
// that has a MIME type, and reports the drop as SDL does: begin and
// positions as SDL's drop events, the data as a DropPayload. As the source
// it follows the pointer while the button is down (SDL keeps it grabbed),
// shows whether the target under it takes the drag (a copy cursor, or one
// of no drop) and gives the data on request; either way data larger than
// 256 KiB goes in pieces (INCR). A drop takes at most 64 MiB of a type; a
// type with more is left out. Xlib is loaded with dlopen() when it is
// needed. Main thread only, X11 driver only.

#include <libngui/platform/extension/platform.hpp>

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

namespace ngui::platform::details {

// Lets \a window (an X11 window of SDL) take drops with all their data; the
// data comes in an SDL event of \a event_type (DropPayload). False if
// it cannot (no Xlib, not an X11 window).
bool accept_x11_drops(SDL_Window* window, std::uint32_t event_type);

// Takes \a window out again, before it is destroyed.
void forget_x11_drops(SDL_Window* window);

// Shows the cursor of a drag out again (after SDL set its own on the
// windows); nothing without one.
void show_x11_drag_cursor();

// Whether a compositing manager runs on the display (it owns
// _NET_WM_CM_S<screen>) or the display is Xwayland, where the Wayland
// compositor is one without saying so (GNOME): only then do transparent windows
// show the desktop behind them. Unlike its neighbors it may be called from any
// thread (Platform::has_transparent_windows() is): it uses only load_xlib(),
// whose one initialization is a function-local static, and a display connection
// of its own that it opens and closes, never SDL's, which belongs to the
// main thread and may not be open yet. The answer can change while the
// program runs (a compositing manager starts or ends), so it is not cached.
bool x11_has_compositor();

// Starts a drag of \a items from \a window (one that takes drops) with the
// mouse button down; it ends with the release, which goes to the window
// as usual. False if there is nothing to drag.
bool start_x11_drag(SDL_Window* window,
                    const std::vector<extension::DragItem>& items);

}  // namespace ngui::platform::details
