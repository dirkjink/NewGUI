/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/export.hpp>

#include <memory>
#include <string>

namespace ngui::text::details {

// A bundled font by its names; an empty family leaves the role to the text
// system.
struct RoleFont {
  std::string family;
  std::string style;
};

// The fonts of the roles, as the current look names them. The look is above
// the text (ADR-152), so it tells them here.
struct RoleFonts {
  RoleFont plain;
  RoleFont bold;
  RoleFont fixed;
};

// From any thread. At first the fonts of the look every program starts with,
// "be". Exported for the text library, which is one of its own.
[[nodiscard]] LIBNGUI_EXPORT std::shared_ptr<const RoleFonts> role_fonts();
void set_role_fonts(RoleFonts fonts);

}  // namespace ngui::text::details
