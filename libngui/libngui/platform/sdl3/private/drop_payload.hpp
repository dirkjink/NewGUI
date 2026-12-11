/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A drop with all its data (module P4), as an event of SDL's queue: the
// Cocoa drop target pushes it, so that it comes after the positions SDL
// queued during the drag. data1 of the event; process_events() deletes it.

#include <vector>

#include <libngui/gfx/point.hpp>
#include <libngui/platform/extension/platform.hpp>

namespace ngui::platform::details {

struct DropPayload {
  std::vector<extension::DragItem> items;
  gfx::Point where;  // in the window's content, logical pixels
};

}  // namespace ngui::platform::details
