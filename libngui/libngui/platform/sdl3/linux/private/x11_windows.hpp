/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What X11 says of windows beside SDL. Restacking them is declared in
// window_stacking.hpp, for every window system.

namespace ngui::platform::details {

// Whether a compositing manager runs on the display (it owns
// _NET_WM_CM_S<screen>) or the display is Xwayland, where the Wayland
// compositor is one without saying so (GNOME): only then do transparent windows
// show the desktop behind them. It may be called from any
// thread (Platform::has_transparent_windows() is): it uses only load_xlib(),
// whose one initialization is a function-local static, and a display connection
// of its own that it opens and closes, never SDL's, which belongs to the
// main thread and may not be open yet. The answer can change while the
// program runs (a compositing manager starts or ends), so it is not cached.
bool x11_has_compositor();

}  // namespace ngui::platform::details
