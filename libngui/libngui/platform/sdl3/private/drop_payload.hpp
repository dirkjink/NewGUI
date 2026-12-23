/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A drop with all its data, as an event of SDL's queue, so that
// it comes after the positions SDL queued during the drag. NewGUI's drop
// targets push it, Cocoa's (cocoa_drag_drop.mm) and X11's
// (x11_drop_target.cpp), as data1 of an event of the type the platform
// registered for it. OLE's (ole_drag_drop.cpp) sends the messages itself.
//
// Who owns the payload: the drop target makes it and owns it until
// SDL_PushEvent() has taken the event; it frees the payload itself if SDL
// refuses the event. From then on the event in SDL's queue is the only
// owner, through a raw pointer, since an SDL event carries nothing else.
// SdlPlatform::process_events() takes it back: the translation
// (sdl_events.cpp) only reads the payload, and deliver_events() in
// sdl_platform.cpp deletes it afterwards. An event still queued when SDL
// shuts down is not handed out any more, and its payload is not freed.

#include <libngui/gfx/point.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <vector>

namespace ngui::platform::details {

struct DropPayload {
  std::vector<extension::DragItem> items;
  gfx::Point where;  // in the window's content, logical pixels
};

}  // namespace ngui::platform::details
