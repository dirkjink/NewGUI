/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/flat_look.hpp>

#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_control_look.hpp>

#include <memory>

namespace ngui::look {

std::shared_ptr<const ControlLook> create_flat_look() {
  return std::make_shared<const details::FlatControlLook>();
}

}  // namespace ngui::look
