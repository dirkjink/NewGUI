// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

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

// The desktop's interface fonts, each a family with or without a style, e.g.
// "Ubuntu Sans" or "Noto Sans Medium"; empty for none. Where such a font is
// installed, it goes before the look's; the bold role takes the bold style of
// the plain font's family.
struct SystemRoleFonts {
  std::string plain;
  std::string fixed;

  bool operator==(const SystemRoleFonts& other) const = default;
};

// The fonts of the roles, as the current look names them. The look is above
// the text (ADR-152), so it tells them here.
struct RoleFonts {
  RoleFont plain;
  RoleFont bold;
  RoleFont fixed;
  // set by set_system_role_fonts() alone
  SystemRoleFonts system = {};
};

// From any thread. At first the fonts of the look every program starts with,
// "be". Exported for the text library, which is one of its own.
[[nodiscard]] LIBNGUI_EXPORT std::shared_ptr<const RoleFonts> role_fonts();
// The look's; the desktop's stay as they are.
void set_role_fonts(RoleFonts fonts);
// The desktop's, or none; the application's part (Application::
// set_system_fonts()). \return Whether they are others than before.
bool set_system_role_fonts(SystemRoleFonts fonts);

}  // namespace ngui::text::details
