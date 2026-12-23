/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Stands in for the bridge to assistive technology in a library built without
// AccessKit (LIBNGUI_WITH_ACCESSKIT): no window has one.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/sdl3/private/accesskit_bridge.hpp>

#include <SDL3/SDL.h>

#include <memory>
#include <string>

namespace ngui::platform::details {

// The interface is the bridge's, which keeps its arguments and has state.
// NOLINTBEGIN(performance-unnecessary-value-param,readability-convert-member-functions-to-static)
std::unique_ptr<AccessKitBridge> AccessKitBridge::create(
    SDL_Window* /*window*/, Messenger /*target*/, std::string /*title*/) {
  return nullptr;
}

AccessKitBridge::~AccessKitBridge() = default;

bool AccessKitBridge::is_active() const { return false; }

void AccessKitBridge::set_tree(const accessibility::AccessibleTree& /*tree*/,
                               double /*scale*/) {}

void AccessKitBridge::push() {}

void AccessKitBridge::set_focused(bool /*focused*/) {}

void AccessKitBridge::set_bounds(double /*x0*/, double /*y0*/, double /*x1*/,
                                 double /*y1*/) {}

// NOLINTEND(performance-unnecessary-value-param,readability-convert-member-functions-to-static)

}  // namespace ngui::platform::details
