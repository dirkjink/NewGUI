/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/HaikuLook.hpp>

#include <libngui/private/looks/PortedLook.hpp>
#include <libngui/private/looks/haiku/HaikuControlLook.hpp>

namespace ngui {

std::shared_ptr<const ControlLook> CreateHaikuLook() {
  return std::make_shared<const detail::PortedLook<compat::HaikuControlLook>>(
      LookInfo{"haiku", "Haiku", 1, ConformanceLevel::C2, {}});
}

}  // namespace ngui
