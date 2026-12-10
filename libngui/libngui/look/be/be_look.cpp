/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/be_look.hpp>

#include <libngui/look/be/private/be_control_look.hpp>
#include <libngui/look/private/ported_look.hpp>

namespace ngui {

std::shared_ptr<const ControlLook> CreateBeLook() {
  return std::make_shared<const detail::PortedLook<compat::BeControlLook>>(
      LookInfo{"be",
               "BeOS",
               1,
               ConformanceLevel::C1,
               {},
               // free fonts close to BeOS R5's Swis721 BT and Courier10 BT
               {{"Liberation Sans", "Regular"},
                {"Liberation Sans", "Bold"},
                {"Liberation Mono", "Regular"}}});
}

}  // namespace ngui
