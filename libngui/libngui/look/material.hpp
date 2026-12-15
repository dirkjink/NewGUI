/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Material: what the window system draws behind a window's pixels.

#include <cstdint>

namespace ngui::look {

/// A material the window system draws behind a window's pixels (NewGUI,
///  specification 18.20): what lies behind the window shows through,
///  blurred and tinted, as behind macOS's menus. A look asks for it
///  (ControlLook::material_tint()) and draws over it translucently; where the
///  platform has none (platform::extension::Platform::has_materials()), the
///  look
/// draws opaquely as before.
enum class Material : std::uint8_t {
  menu  ///< Behind a menu (macOS: NSVisualEffectMaterialMenu).
};

}  // namespace ngui::look
