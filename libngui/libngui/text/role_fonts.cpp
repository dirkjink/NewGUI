/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/private/role_fonts.hpp>

#include <memory>
#include <mutex>
#include <utility>

namespace ngui::text::details {

namespace {

std::mutex& role_fonts_lock() {
  static std::mutex value;
  return value;
}
std::shared_ptr<const RoleFonts>& current_role_fonts() {
  static std::shared_ptr<const RoleFonts> value =
      std::make_shared<const RoleFonts>(RoleFonts{
          .plain = {.family = "Liberation Sans", .style = "Regular"},
          .bold = {.family = "Liberation Sans", .style = "Bold"},
          .fixed = {.family = "Liberation Mono", .style = "Regular"}});
  return value;
}

}  // namespace

std::shared_ptr<const RoleFonts> role_fonts() {
  const std::scoped_lock lock(role_fonts_lock());
  return current_role_fonts();
}

void set_role_fonts(RoleFonts fonts) {
  auto changed = std::make_shared<const RoleFonts>(std::move(fonts));
  const std::scoped_lock lock(role_fonts_lock());
  current_role_fonts() = std::move(changed);
}

}  // namespace ngui::text::details
