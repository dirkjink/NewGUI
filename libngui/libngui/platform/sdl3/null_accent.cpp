/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// No accent color of the system: Linux without D-Bus's headers at build time.

#include <libngui/platform/sdl3/private/system_accent.hpp>

#include <memory>

namespace ngui::platform::details {

// The signature in system_accent.hpp, whose other implementations keep the
// function.
// NOLINTBEGIN(performance-unnecessary-value-param)
std::unique_ptr<SystemAccent> create_system_accent(
    SystemAccent::Changed /*changed*/) {
  return nullptr;
}
// NOLINTEND(performance-unnecessary-value-param)

}  // namespace ngui::platform::details
