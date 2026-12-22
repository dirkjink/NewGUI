/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/be_look.hpp>

#include <libngui/look/be/private/be_control_look.hpp>
#include <libngui/look/control_look.hpp>

#include <memory>

namespace ngui::look {

std::shared_ptr<const ControlLook> create_be_look() {
  return std::make_shared<const details::BeControlLook>();
}

}  // namespace ngui::look
