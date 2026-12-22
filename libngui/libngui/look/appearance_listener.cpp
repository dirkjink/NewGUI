/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/private/appearance_listener.hpp>

#include <atomic>

namespace ngui::look::details {

namespace {

std::atomic<const AppearanceListener*>& current_listener() {
  static constinit std::atomic<const AppearanceListener*> value = nullptr;
  return value;
}

}  // namespace

void set_appearance_listener(const AppearanceListener* listener) {
  current_listener() = listener;
}

void tell_look_changed() {
  if (const AppearanceListener* listener = current_listener()) {
    listener->look_changed();
  }
}

void tell_colors_changed() {
  if (const AppearanceListener* listener = current_listener()) {
    listener->colors_changed();
  }
}

}  // namespace ngui::look::details
