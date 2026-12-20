/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69): the constants that several files of FlatControlLook use.
 *
 * Not inline, so that they keep the internal linkage they had in
 * flat_control_look.cpp: haiku_control_look_constants.hpp has a
 * button_pop_up_indicator_width of its own, of another type and value.
 *
 * The rest of the class is in flat_control_look.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

#pragma once

#include <libngui/compat/private/interface_defs.hpp>

namespace ngui::compat {

// NewGUI: kEdgeBevelLightTint, kEdgeBevelShadowTint (both 1.0) and
// kHoverTintFactor (0.55) are left out; Haiku defines them but does not use
// them here.
constexpr float default_radius = 3.0F;

constexpr float button_pop_up_indicator_width = 11;

}  // namespace ngui::compat
