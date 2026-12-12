/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Drag & drop with other applications on Windows (module P4), through OLE:
// an IDataObject of DragItems for DoDragDrop(), an IDropSource, and an
// IDropTarget that takes the place of SDL's and reports drops with all
// their data. Main thread, which SDL has made OLE's (OleInitialize()).
// Windows only; no Windows header here, as in accesskit_bridge.hpp.

#include <functional>
#include <vector>

#include <libngui/gfx/point.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

namespace ngui::platform::details {

// Maps a point on the screen in device pixels to the window's content in
// logical pixels.
using ScreenToContent = std::function<gfx::Point(long x, long y)>;

// Replaces the drop target of the window \a hwnd (an HWND) by one that sends
// msg_drop_begin, msg_drop_position, drop_data and msg_drop_complete to \a
// target, at points of its content in logical pixels (device pixels divided by
// what
// \a density gives). Returns what revoke_drop_target() takes, or nullptr if
// OLE refuses.
void* register_drop_target(void* hwnd, Messenger target,
                           std::function<float()> density);

// Takes the drop target away from \a hwnd again and releases \a handle.
void revoke_drop_target(void* hwnd, void* handle);

// Runs a drag of \a items to other applications until it ends (DoDragDrop()),
// with the mouse button down.
void run_system_drag(const std::vector<extension::DragItem>& items);

// For tests: an IDataObject* with \a items in Windows' formats (one
// reference), and the items an IDataObject* holds, by MIME type.
void* make_data_object(const std::vector<extension::DragItem>& items);
std::vector<extension::DragItem> items_of(void* data_object);

// For tests: an IDropTarget* as register_drop_target() makes it, not
// registered (one reference).
void* make_drop_target(Messenger target, ScreenToContent to_content);

}  // namespace ngui::platform::details
