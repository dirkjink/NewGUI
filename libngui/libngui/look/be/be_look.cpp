/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>

#include <libngui/look/be/private/be_control_look.hpp>
#include <libngui/look/private/ported_look.hpp>

#include <memory>

namespace ngui::look {

std::shared_ptr<const ControlLook> create_be_look() {
  return std::make_shared<const details::PortedLook<compat::BeControlLook>>(
      LookInfo{
          .id = "be",
          .display_name = "BeOS",
          .version = 1,
          .required = ConformanceLevel::c1,
          .extended_caps = {},
          // free fonts close to BeOS R5's Swis721 BT and Courier10 BT
          .fonts = {
              .plain = {.family = "Liberation Sans", .style = "Regular"},
              .bold = {.family = "Liberation Sans", .style = "Bold"},
              .fixed = {.family = "Liberation Mono", .style = "Regular"}}});
}

}  // namespace ngui::look
