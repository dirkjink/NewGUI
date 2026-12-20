/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69): the constants that several files of HaikuControlLook use.
 *
 * Not inline, so that they keep the internal linkage they had in
 * haiku_control_look.cpp: flat_control_look_constants.hpp has a
 * button_pop_up_indicator_width of its own, of another type and value.
 *
 * The rest of the class is in haiku_control_look.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#pragma once

#include <cstdint>

namespace ngui::compat {

constexpr float hover_tint_factor = 0.85F;

// NewGUI: Haiku's B_USE_ITEM_SPACING (InterfaceDefs.h), the only spacing
// constant the look composes.
constexpr std::int32_t use_item_spacing = -1003;

constexpr std::int32_t button_pop_up_indicator_width = use_item_spacing;

}  // namespace ngui::compat
