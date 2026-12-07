/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// The modifier key symbols menu items draw beside their shortcuts (Haiku's
// MenuPrivate::MenuItemShift() ...). Internal.


#include <cstdint>

#include <libngui/gfx/GlyphRun.hpp>


namespace ngui {


enum class MenuSymbol : std::uint8_t {
	Shift,
	Control,
	Option,
	Alt,
	Menu,
	Command		// NewGUI: ⌘, the Command key of Mac keyboards; stays the last
				// (MenuSymbolImage() keeps one image per symbol)
};


// The image of \a symbol, registered on first use.
gfx::ImageHandle				MenuSymbolImage(MenuSymbol symbol);

// Haiku's width of \a symbol: its pixels - 1.
float							MenuSymbolWidth(MenuSymbol symbol);

// The symbols of the keys that are Command and Control: Alt and Ctrl as in
// Haiku's default keymap, Ctrl and Alt with BCommandKey::Control
// (BApplication::SetCommandKey()); on macOS ⌘ and Ctrl.
MenuSymbol						CommandSymbol();
MenuSymbol						ControlSymbol();


} // namespace ngui
