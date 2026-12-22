/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/export.hpp>
#include <libngui/messenger.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace ngui {
class Handler;
class Window;
}  // namespace ngui

namespace ngui::details {

// Posts a message with \a what to every window of the process (in
// window.cpp, which keeps the list).
void post_to_windows(std::uint32_t what);

// A window of the process and its title, kept with the list, so that other
// threads (the application's scripting, specification 20.7) find a window
// by its title without touching it.
struct WindowEntry {
  Messenger messenger;
  std::string title;
  // its place in the order the windows were made
  std::uint64_t serial = 0;
};

// The windows of the process with their titles, in the order they were
// made.
LIBNGUI_EXPORT
std::vector<WindowEntry> window_entries();

// The serial the next window will get.
LIBNGUI_EXPORT
std::uint64_t next_window_serial();

}  // namespace ngui::details

namespace ngui::details {

// What Record & Replay needs of a window, on its thread.
struct WindowAccess {
  LIBNGUI_EXPORT static std::uint64_t serial(const Window& window);
  // The scale of the window's surface (the "be:scale" of msg_window_resized).
  LIBNGUI_EXPORT static float scale(const Window& window);
  // The index of \a handler among the window's open popups, -1 if it is
  // none of them.
  LIBNGUI_EXPORT static std::int32_t popup_index(const Window& window,
                                                 const Handler* handler);
  // Whether what is typed goes into a view kept out of recordings: the
  // focus, a view that hears the keys besides it (EventMask::keyboard), or
  // a view one of them is in, is View::is_input_private() (specification 20.8,
  // T5).
  LIBNGUI_EXPORT static bool masks_input(const Window& window);
};

}  // namespace ngui::details
