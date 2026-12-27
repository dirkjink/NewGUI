// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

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
  const std::scoped_lock lock(role_fonts_lock());
  fonts.system = current_role_fonts()->system;
  current_role_fonts() = std::make_shared<const RoleFonts>(std::move(fonts));
}

bool set_system_role_fonts(SystemRoleFonts fonts) {
  const std::scoped_lock lock(role_fonts_lock());
  if (current_role_fonts()->system == fonts) {
    return false;
  }
  RoleFonts changed = *current_role_fonts();
  changed.system = std::move(fonts);
  current_role_fonts() = std::make_shared<const RoleFonts>(std::move(changed));
  return true;
}

}  // namespace ngui::text::details
