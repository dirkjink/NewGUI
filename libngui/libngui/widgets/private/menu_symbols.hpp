/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The modifier key symbols menu items draw beside their shortcuts (Haiku's
// MenuPrivate::MenuItemShift() ...). Internal.

#include <libngui/gfx/glyph_run.hpp>

#include <cstdint>

namespace ngui::widgets::details {

enum class MenuSymbol : std::uint8_t {
  shift,
  control,
  option,
  alt,
  menu,
  command  // NewGUI: ⌘, the Command key of Mac keyboards; stays the last
           // (menu_symbol_image() keeps one image per symbol)
};

// The image of \a symbol, registered on first use.
[[nodiscard]] gfx::ImageHandle menu_symbol_image(MenuSymbol symbol);

// Haiku's width of \a symbol: its pixels - 1.
[[nodiscard]] float menu_symbol_width(MenuSymbol symbol);

// The symbols of the keys that are Command and Control: Alt and Ctrl as in
// Haiku's default keymap, Ctrl and Alt with CommandKey::control
// (Application::set_command_key()); on macOS ⌘ and Ctrl.
[[nodiscard]] MenuSymbol command_symbol();
[[nodiscard]] MenuSymbol control_symbol();

}  // namespace ngui::widgets::details
